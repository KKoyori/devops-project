#include "store.hpp"

#include <doctest/doctest.h>

#include <cstdlib>
#include <thread>

// Test d'intégration, ignoré si TEST_DATABASE_URL n'est pas défini.
TEST_CASE("cycle de vie d'une collection dans PostgreSQL") {
  const char* url = std::getenv("TEST_DATABASE_URL");
  if (url == nullptr) {
    MESSAGE("TEST_DATABASE_URL non défini, test ignoré");
    return;
  }
  PostgresStore store(url);

  // Plusieurs réplicas démarrent en même temps.
  {
    std::vector<std::jthread> replicas;
    for (int i = 0; i < 4; ++i) {
      replicas.emplace_back([&] { CHECK_NOTHROW(store.migrate()); });
    }
  }
  CHECK_NOTHROW(store.checkReady());

  const std::string user = "test-lifecycle";
  const Card card{42, "Éruption", "L'extrait", "img", "url", "epic"};
  store.remove(user, card.pageId);

  CHECK(store.add(user, card));
  CHECK_FALSE(store.add(user, card));
  CHECK(store.list(user) == std::vector{card});

  // Toutes les connexions sont coupées, comme lors d'une bascule.
  {
    pqxx::connection admin(url);
    pqxx::work tx(admin);
    tx.exec(
        "SELECT pg_terminate_backend(pid) FROM pg_stat_activity"
        " WHERE pid <> pg_backend_pid() AND backend_type = 'client backend'");
    tx.commit();
  }
  CHECK(store.list(user).size() == 1);

  CHECK(store.remove(user, card.pageId));
  CHECK_FALSE(store.remove(user, card.pageId));
  CHECK(store.list(user).empty());
}

TEST_CASE("une base injoignable lève une exception") {
  PostgresStore store("postgres://u:p@127.0.0.1:1/db");
  CHECK_THROWS(store.checkReady());
}
