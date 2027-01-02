#include "metrics.hpp"

#include <prometheus/text_serializer.h>

namespace {
const prometheus::Histogram::BucketBoundaries kBuckets{0.005, 0.01, 0.025, 0.05, 0.1,
                                                       0.25,  0.5,  1,     2.5,  5};
}  // namespace

Metrics::Metrics()
    : requestDuration_(prometheus::BuildHistogram()
                           .Name("wikimaster_http_request_duration_seconds")
                           .Help("Durée des requêtes HTTP.")
                           .Register(registry_)),
      cardsCollected_(prometheus::BuildCounter()
                          .Name("wikimaster_cards_collected_total")
                          .Help("Nombre de cartes collectées, par rareté.")
                          .Register(registry_)) {
  // Prometheus mesure des hausses : sans départ à zéro, il ne verrait pas la
  // première carte de chaque rareté.
  for (const auto* rarity : {"common", "rare", "epic", "legendary"}) {
    cardsCollected_.Add({{"rarity", rarity}});
  }
}

void Metrics::observeRequest(const std::string& method, const std::string& route, int status,
                             double seconds) {
  requestDuration_
      .Add({{"method", method}, {"route", route}, {"status", std::to_string(status)}}, kBuckets)
      .Observe(seconds);
}

void Metrics::cardCollected(const std::string& rarity) {
  cardsCollected_.Add({{"rarity", rarity}}).Increment();
}

std::string Metrics::serialize() const {
  return prometheus::TextSerializer{}.Serialize(registry_.Collect());
}
