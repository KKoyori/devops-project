#pragma once

#include <cstdint>
#include <string>

// Carte générée à partir d'un article de Wikipédia.
struct Card {
  std::int64_t pageId = 0;
  std::string title{};
  std::string extract{};
  std::string imageUrl{};
  std::string pageUrl{};
  std::string rarity{};

  bool operator==(const Card&) const = default;
};
