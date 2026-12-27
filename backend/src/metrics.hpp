#pragma once

#include <prometheus/counter.h>
#include <prometheus/histogram.h>
#include <prometheus/registry.h>

#include <string>

// Métriques exposées à Prometheus.
class Metrics {
 public:
  Metrics();

  void observeRequest(const std::string& method, const std::string& route, int status,
                      double seconds);
  void cardCollected(const std::string& rarity);

  // Métriques au format texte de Prometheus.
  std::string serialize() const;

 private:
  prometheus::Registry registry_;
  prometheus::Family<prometheus::Histogram>& requestDuration_;
  prometheus::Family<prometheus::Counter>& cardsCollected_;
};
