#include "store.hpp"

#include <utility>

namespace {
// Empêche deux réplicas de créer le schéma en même temps.
constexpr int kMigrationLock = 7'420'001;

constexpr auto kSchema = R"sql(
CREATE TABLE IF NOT EXISTS collected_cards (
    username     TEXT        NOT NULL,
    page_id      BIGINT      NOT NULL,
    title        TEXT        NOT NULL,
    extract      TEXT        NOT NULL,
    image_url    TEXT        NOT NULL,
    page_url     TEXT        NOT NULL,
    rarity       TEXT        NOT NULL,
    collected_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    PRIMARY KEY (username, page_id)
)
)sql";

// Sans ces délais, une requête resterait bloquée plusieurs minutes quand le
// nœud de la base disparaît sans fermer ses connexions.
std::string withTimeouts(const std::string& url) {
  const char separator = url.find('?') == std::string::npos ? '?' : '&';
  return url + separator + "connect_timeout=3&tcp_user_timeout=5000";
}
}  // namespace

PostgresStore::PostgresStore(const std::string& databaseUrl)
    : databaseUrl_(withTimeouts(databaseUrl)) {}

PostgresStore::Connection PostgresStore::acquire() {
  {
    const std::lock_guard lock(mutex_);
    if (!idle_.empty()) {
      auto connection = std::move(idle_.back());
      idle_.pop_back();
      return connection;
    }
  }
  return std::make_unique<pqxx::connection>(databaseUrl_);
}

void PostgresStore::release(Connection connection) {
  const std::lock_guard lock(mutex_);
  idle_.push_back(std::move(connection));
}

void PostgresStore::dropIdle() {
  const std::lock_guard lock(mutex_);
  idle_.clear();
}

template <typename Query>
auto PostgresStore::transact(Query query) {
  const auto attempt = [&] {
    auto connection = acquire();
    auto result = [&] {
      pqxx::work tx(*connection);
      auto value = query(tx);
      tx.commit();
      return value;
    }();
    release(std::move(connection));
    return result;
  };

  try {
    return attempt();
  } catch (const pqxx::broken_connection&) {
    dropIdle();
    return attempt();
  }
}

void PostgresStore::migrate() {
  transact([](pqxx::work& tx) {
    tx.exec("SELECT pg_advisory_xact_lock($1)", pqxx::params{kMigrationLock});
    return tx.exec(kSchema);
  });
}

void PostgresStore::checkReady() {
  transact([](pqxx::work& tx) { return tx.exec("SELECT 1 FROM collected_cards LIMIT 1"); });
}

bool PostgresStore::add(const std::string& user, const Card& card) {
  return transact([&](pqxx::work& tx) {
    const auto result = tx.exec(
        "INSERT INTO collected_cards"
        " (username, page_id, title, extract, image_url, page_url, rarity)"
        " VALUES ($1, $2, $3, $4, $5, $6, $7) ON CONFLICT DO NOTHING",
        pqxx::params{user, card.pageId, card.title, card.extract, card.imageUrl, card.pageUrl,
                     card.rarity});
    return result.affected_rows() == 1;
  });
}

std::vector<Card> PostgresStore::list(const std::string& user) {
  return transact([&](pqxx::work& tx) {
    const auto rows = tx.exec(
        "SELECT page_id, title, extract, image_url, page_url, rarity"
        " FROM collected_cards WHERE username = $1"
        " ORDER BY collected_at DESC, page_id",
        pqxx::params{user});

    std::vector<Card> cards;
    for (const auto& row : rows) {
      cards.push_back({
          .pageId = row[0].as<std::int64_t>(),
          .title = row[1].as<std::string>(),
          .extract = row[2].as<std::string>(),
          .imageUrl = row[3].as<std::string>(),
          .pageUrl = row[4].as<std::string>(),
          .rarity = row[5].as<std::string>(),
      });
    }
    return cards;
  });
}

bool PostgresStore::remove(const std::string& user, std::int64_t pageId) {
  return transact([&](pqxx::work& tx) {
    const auto result = tx.exec("DELETE FROM collected_cards WHERE username = $1 AND page_id = $2",
                                pqxx::params{user, pageId});
    return result.affected_rows() == 1;
  });
}
