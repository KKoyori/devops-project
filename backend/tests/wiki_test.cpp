#include "wiki.hpp"

#include <doctest/doctest.h>

TEST_CASE("les cartes sont triées par pertinence") {
  const auto cards = parseCards(R"({"query":{"pages":[
    {"pageid":2,"title":"Second","index":2,"length":100},
    {"pageid":1,"title":"Premier","index":1,"length":70000,
     "extract":"Texte","fullurl":"url","thumbnail":{"source":"img"}}]}})");

  REQUIRE(cards.size() == 2);
  CHECK(cards[0] == Card{1, "Premier", "Texte", "img", "url", "epic"});
  CHECK(cards[1].title == "Second");
  CHECK(cards[1].imageUrl.empty());
}

TEST_CASE("les articles absents sont ignorés") {
  CHECK(parseCards(R"({"query":{"pages":[{"pageid":9,"missing":true}]}})").empty());
  CHECK(parseCards(R"({"batchcomplete":true})").empty());
}

TEST_CASE("les réponses en erreur sont signalées") {
  CHECK_THROWS_AS(parseCards(R"({"error":{"code":"ratelimited"}})"), WikiError);
  CHECK_THROWS_AS(parseCards("<html>"), WikiError);
}

TEST_CASE("un serveur injoignable est signalé") {
  WikiClient client("http://127.0.0.1:1");
  CHECK_THROWS_AS(client.search("volcan"), WikiError);
}

TEST_CASE("la rareté suit la taille de l'article") {
  CHECK(rarityFor(0) == "common");
  CHECK(rarityFor(19'999) == "common");
  CHECK(rarityFor(20'000) == "rare");
  CHECK(rarityFor(60'000) == "epic");
  CHECK(rarityFor(150'000) == "legendary");
}
