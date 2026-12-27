#include "api.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <functional>
#include <nlohmann/json.hpp>

#include "log.hpp"

using httplib::Request;
using httplib::Response;
using nlohmann::json;

namespace {
constexpr std::size_t kMaxQueryLength = 200;
constexpr std::size_t kMaxBodyLength = 1024;

// Erreur à renvoyer telle quelle au client.
struct HttpError {
  int status;
  std::string message;
};

json toJson(const Card& card) {
  return {{"pageId", card.pageId},     {"title", card.title},     {"extract", card.extract},
          {"imageUrl", card.imageUrl}, {"pageUrl", card.pageUrl}, {"rarity", card.rarity}};
}

json toJson(const std::vector<Card>& cards) {
  auto array = json::array();
  for (const auto& card : cards) array.push_back(toJson(card));
  return array;
}

void reply(Response& res, int status, const json& body) {
  res.status = status;
  res.set_content(body.dump(), "application/json");
}

std::string userOf(const Request& req) {
  const auto& user = req.path_params.at("user");
  const bool valid = user.size() >= 2 && user.size() <= 32 &&
                     std::ranges::all_of(user, [](unsigned char c) {
                       return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                              (c >= '0' && c <= '9') || c == '_' || c == '-';
                     });
  if (!valid) throw HttpError{400, "pseudo invalide"};
  return user;
}

std::int64_t pageIdFromPath(const Request& req) {
  const auto& text = req.path_params.at("pageId");
  std::int64_t id = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), id);
  if (error != std::errc{} || end != text.data() + text.size() || id <= 0) {
    throw HttpError{400, "pageId invalide"};
  }
  return id;
}

std::int64_t pageIdFromBody(const Request& req) {
  const auto body = json::parse(req.body, nullptr, false);
  if (body.is_object() && body.contains("pageId") && body["pageId"].is_number_integer()) {
    if (const auto id = body["pageId"].get<std::int64_t>(); id > 0) return id;
  }
  throw HttpError{400, "pageId invalide"};
}

// Ajoute à une route la gestion des erreurs et la mesure de sa durée. La
// métrique porte le motif de la route, pas l'URL, pour éviter une série par
// joueur.
httplib::Server::Handler instrument(Metrics& metrics, std::string route,
                                    std::function<void(const Request&, Response&)> handler) {
  return [&metrics, route = std::move(route), handler = std::move(handler)](const Request& req,
                                                                            Response& res) {
    const auto start = std::chrono::steady_clock::now();
    try {
      handler(req, res);
    } catch (const HttpError& e) {
      reply(res, e.status, {{"error", e.message}});
    } catch (const WikiError& e) {
      logLine("error", "wikipedia", e.what());
      reply(res, 502, {{"error", "Wikipédia est indisponible"}});
    } catch (const std::exception& e) {
      logLine("error", req.method + " " + route, e.what());
      reply(res, 500, {{"error", "erreur interne"}});
    }
    const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
    metrics.observeRequest(req.method, route, res.status, elapsed.count());
  };
}
}  // namespace

void registerRoutes(httplib::Server& server, CardSource& cards, Collections& collections,
                    Metrics& metrics) {
  server.set_payload_max_length(kMaxBodyLength);

  // Ne vérifie pas la base : une panne de PostgreSQL ne doit pas provoquer le
  // redémarrage de tous les pods.
  server.Get("/healthz", [](const Request&, Response& res) { reply(res, 200, {{"status", "ok"}}); });

  server.Get("/ready", [&](const Request&, Response& res) {
    try {
      collections.checkReady();
      reply(res, 200, {{"status", "ready"}});
    } catch (const std::exception& e) {
      logLine("warn", "base indisponible", e.what());
      reply(res, 503, {{"error", "base de données indisponible"}});
    }
  });

  const std::string searchRoute = "/api/cards/search";
  server.Get(searchRoute, instrument(metrics, searchRoute, [&](const Request& req, Response& res) {
               const auto query = req.get_param_value("q");
               if (query.find_first_not_of(" \t\r\n") == std::string::npos ||
                   query.size() > kMaxQueryLength) {
                 throw HttpError{400, "recherche vide ou trop longue"};
               }
               reply(res, 200, toJson(cards.search(query)));
             }));

  const std::string cardsRoute = "/api/users/:user/cards";
  server.Get(cardsRoute, instrument(metrics, cardsRoute, [&](const Request& req, Response& res) {
               reply(res, 200, toJson(collections.list(userOf(req))));
             }));

  // La carte est relue sur Wikipédia : le client choisit l'article, il ne peut
  // pas inventer une carte ou sa rareté.
  server.Post(cardsRoute, instrument(metrics, cardsRoute, [&](const Request& req, Response& res) {
                const auto user = userOf(req);
                const auto card = cards.get(pageIdFromBody(req));
                if (!card) throw HttpError{404, "article introuvable"};
                if (!collections.add(user, *card)) {
                  throw HttpError{409, "carte déjà dans la collection"};
                }
                metrics.cardCollected(card->rarity);
                reply(res, 201, toJson(*card));
              }));

  const std::string cardRoute = "/api/users/:user/cards/:pageId";
  server.Delete(cardRoute, instrument(metrics, cardRoute, [&](const Request& req, Response& res) {
                  if (!collections.remove(userOf(req), pageIdFromPath(req))) {
                    throw HttpError{404, "carte absente de la collection"};
                  }
                  res.status = 204;
                }));
}
