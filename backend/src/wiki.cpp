#include "wiki.hpp"

#include <httplib.h>

#include <algorithm>
#include <nlohmann/json.hpp>
#include <utility>

namespace {
constexpr auto kSearchLimit = "12";
constexpr auto kUserAgent = "wiki-master/1.0";
constexpr int kTimeoutSeconds = 5;
}  // namespace

WikiClient::WikiClient(std::string baseUrl) : baseUrl_(std::move(baseUrl)) {}

std::vector<Card> WikiClient::search(const std::string& query) {
  return request({{"generator", "search"}, {"gsrsearch", query}, {"gsrlimit", kSearchLimit}});
}

std::optional<Card> WikiClient::get(std::int64_t pageId) {
  auto cards = request({{"pageids", std::to_string(pageId)}});
  if (cards.empty()) return std::nullopt;
  return cards.front();
}

std::vector<Card> WikiClient::request(std::multimap<std::string, std::string> params) const {
  params.insert({{"action", "query"},
                 {"format", "json"},
                 {"formatversion", "2"},
                 {"prop", "extracts|pageimages|info"},
                 {"inprop", "url"},
                 {"exintro", "1"},
                 {"explaintext", "1"},
                 {"exsentences", "2"},
                 {"exlimit", "max"},
                 {"piprop", "thumbnail"},
                 {"pithumbsize", "400"},
                 {"pilimit", "max"}});

  // Un client par requête : httplib::Client n'est pas fait pour être partagé
  // entre plusieurs threads.
  httplib::Client client(baseUrl_);
  client.set_connection_timeout(kTimeoutSeconds);
  client.set_read_timeout(kTimeoutSeconds);

  const auto response =
      client.Get("/w/api.php", params, httplib::Headers{{"User-Agent", kUserAgent}});
  if (!response) throw WikiError("connexion: " + httplib::to_string(response.error()));
  if (response->status != 200) throw WikiError("statut " + std::to_string(response->status));
  return parseCards(response->body);
}

std::vector<Card> parseCards(const std::string& body) {
  try {
    const auto json = nlohmann::json::parse(body);
    if (json.contains("error")) throw WikiError(json["error"].value("code", "erreur inconnue"));
    // Une recherche sans résultat n'a pas de champ "query".
    if (!json.contains("query")) return {};

    auto pages = json["query"].at("pages").get<std::vector<nlohmann::json>>();
    std::ranges::sort(pages, {}, [](const auto& page) { return page.value("index", 0); });

    std::vector<Card> cards;
    for (const auto& page : pages) {
      if (page.value("missing", false)) continue;
      cards.push_back({
          .pageId = page.at("pageid"),
          .title = page.at("title"),
          .extract = page.value("extract", ""),
          .imageUrl = page.contains("thumbnail") ? page["thumbnail"].value("source", "") : "",
          .pageUrl = page.value("fullurl", ""),
          .rarity = rarityFor(page.value("length", std::int64_t{0})),
      });
    }
    return cards;
  } catch (const nlohmann::json::exception& e) {
    throw WikiError(std::string("réponse invalide: ") + e.what());
  }
}

std::string rarityFor(std::int64_t length) {
  if (length >= 150'000) return "legendary";
  if (length >= 60'000) return "epic";
  if (length >= 20'000) return "rare";
  return "common";
}
