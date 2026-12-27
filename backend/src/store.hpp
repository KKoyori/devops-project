#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <pqxx/pqxx>
#include <string>
#include <vector>

#include "card.hpp"

// Collections des joueurs. L'interface permet de tester l'API sans base.
class Collections {
 public:
  virtual ~Collections() = default;
  // Lève une exception si la base ne peut pas servir de requêtes.
  virtual void checkReady() = 0;
  // Renvoie false si la carte était déjà dans la collection.
  virtual bool add(const std::string& user, const Card& card) = 0;
  virtual std::vector<Card> list(const std::string& user) = 0;
  // Renvoie false si la carte n'était pas dans la collection.
  virtual bool remove(const std::string& user, std::int64_t pageId) = 0;
};

class PostgresStore : public Collections {
 public:
  explicit PostgresStore(const std::string& databaseUrl);

  // Crée le schéma s'il n'existe pas.
  void migrate();

  void checkReady() override;
  bool add(const std::string& user, const Card& card) override;
  std::vector<Card> list(const std::string& user) override;
  bool remove(const std::string& user, std::int64_t pageId) override;

 private:
  using Connection = std::unique_ptr<pqxx::connection>;

  Connection acquire();
  void release(Connection connection);
  void dropIdle();

  // Exécute une requête dans une transaction, avec un nouvel essai si la
  // connexion a été coupée (bascule de PostgreSQL vers un autre nœud).
  template <typename Query>
  auto transact(Query query);

  std::string databaseUrl_;
  std::mutex mutex_;
  std::vector<Connection> idle_;
};
