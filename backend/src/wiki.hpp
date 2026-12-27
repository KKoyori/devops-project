#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "card.hpp"

// Wikipédia est injoignable ou a répondu une erreur.
struct WikiError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

// Source de cartes. L'interface permet de tester l'API sans réseau.
class CardSource {
 public:
  virtual ~CardSource() = default;
  virtual std::vector<Card> search(const std::string& query) = 0;
  virtual std::optional<Card> get(std::int64_t pageId) = 0;
};

class WikiClient : public CardSource {
 public:
  explicit WikiClient(std::string baseUrl);
  std::vector<Card> search(const std::string& query) override;
  std::optional<Card> get(std::int64_t pageId) override;

 private:
  std::vector<Card> request(std::multimap<std::string, std::string> params) const;

  std::string baseUrl_;
};

// Convertit une réponse de l'API MediaWiki en cartes, triées par pertinence.
std::vector<Card> parseCards(const std::string& body);

// La rareté dépend de la taille de l'article en octets.
std::string rarityFor(std::int64_t length);
