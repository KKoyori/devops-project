#include "api.hpp"

#include <doctest/doctest.h>

#include <thread>

namespace {
struct FakeCards : CardSource {
  bool down = false;
  bool found = true;

  std::vector<Card> search(const std::string&) override {
    if (down) throw WikiError("panne");
    return {Card{.pageId = 1, .title = "Volcan"}};
  }
  std::optional<Card> get(std::int64_t id) override {
    if (down) throw WikiError("panne");
    if (!found) return std::nullopt;
    return Card{.pageId = id, .title = "Volcan", .rarity = "epic"};
  }
};

struct FakeCollections : Collections {
  bool down = false;
  bool changed = true;

  void check() const {
    if (down) throw std::runtime_error("panne");
  }
  void checkReady() override { check(); }
  bool add(const std::string&, const Card&) override {
    check();
    return changed;
  }
  std::vector<Card> list(const std::string&) override {
    check();
    return {};
  }
  bool remove(const std::string&, std::int64_t) override {
    check();
    return changed;
  }
};

// Démarre l'API sur un port libre, avec des dépendances simulées.
struct TestServer {
  FakeCards cards;
  FakeCollections collections;
  Metrics metrics;
  httplib::Server server;
  int port;
  std::jthread thread;

  TestServer() {
    registerRoutes(server, cards, collections, metrics);
    port = server.bind_to_any_port("127.0.0.1");
    thread = std::jthread([this] { server.listen_after_bind(); });
    server.wait_until_ready();
  }
  ~TestServer() { server.stop(); }

  int status(const std::string& method, const std::string& path, const std::string& body = "") {
    httplib::Request req;
    req.method = method;
    req.path = path;
    req.body = body;
    httplib::Client client("127.0.0.1", port);
    const auto res = client.send(req);
    REQUIRE(res);
    return res->status;
  }
};

const std::string kCards = "/api/users/lucas/cards";
}  // namespace

TEST_CASE("sondes") {
  TestServer s;
  CHECK(s.status("GET", "/healthz") == 200);
  CHECK(s.status("GET", "/ready") == 200);

  s.collections.down = true;
  CHECK(s.status("GET", "/healthz") == 200);
  CHECK(s.status("GET", "/ready") == 503);
}

TEST_CASE("recherche") {
  TestServer s;
  CHECK(s.status("GET", "/api/cards/search?q=volcan") == 200);
  CHECK(s.status("GET", "/api/cards/search") == 400);
  CHECK(s.status("GET", "/api/cards/search?q=%20") == 400);
  CHECK(s.status("GET", "/api/cards/search?q=" + std::string(201, 'a')) == 400);

  s.cards.down = true;
  CHECK(s.status("GET", "/api/cards/search?q=volcan") == 502);
}

TEST_CASE("collection") {
  TestServer s;
  CHECK(s.status("GET", kCards) == 200);
  CHECK(s.status("GET", "/api/users/a/cards") == 400);
  CHECK(s.status("GET", "/api/users/a%20b/cards") == 400);

  s.collections.down = true;
  CHECK(s.status("GET", kCards) == 500);
}

TEST_CASE("ajout d'une carte") {
  TestServer s;
  CHECK(s.status("POST", kCards, R"({"pageId":1})") == 201);
  CHECK(s.metrics.serialize().find(R"(wikimaster_cards_collected_total{rarity="epic"} 1)") !=
        std::string::npos);

  for (const auto* body : {"{}", "pas du json", "[]", R"({"pageId":"1"})", R"({"pageId":-1})"}) {
    CAPTURE(body);
    CHECK(s.status("POST", kCards, body) == 400);
  }

  s.collections.changed = false;
  CHECK(s.status("POST", kCards, R"({"pageId":1})") == 409);
  s.cards.found = false;
  CHECK(s.status("POST", kCards, R"({"pageId":1})") == 404);
}

TEST_CASE("retrait d'une carte") {
  TestServer s;
  CHECK(s.status("DELETE", kCards + "/1") == 204);
  CHECK(s.status("DELETE", kCards + "/x") == 400);
  CHECK(s.status("DELETE", kCards + "/1x") == 400);

  s.collections.changed = false;
  CHECK(s.status("DELETE", kCards + "/1") == 404);
}

TEST_CASE("les métriques regroupent les joueurs sous une même route") {
  TestServer s;
  s.status("GET", kCards);
  s.status("GET", "/api/users/marin/cards");
  const auto text = s.metrics.serialize();
  CHECK(text.find(R"(wikimaster_cards_collected_total{rarity="legendary"} 0)") !=
        std::string::npos);
  CHECK(text.find(R"(route="/api/users/:user/cards")") != std::string::npos);
  CHECK(text.find("marin") == std::string::npos);
}
