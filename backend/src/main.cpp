#include <csignal>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <mutex>
#include <string>
#include <thread>

#include "api.hpp"
#include "log.hpp"

namespace {
constexpr int kHttpPort = 8080;
constexpr int kMetricsPort = 9090;

std::string env(const char* name, const std::string& fallback) {
  const char* value = std::getenv(name);
  return value != nullptr && *value != '\0' ? value : fallback;
}

// Réessaie jusqu'à ce que la base soit disponible. En attendant, /ready répond
// 503 et le pod ne reçoit pas de trafic.
void migrateWhenReady(const std::stop_token& stop, PostgresStore& store) {
  std::mutex mutex;
  std::condition_variable_any wakeUp;
  while (!stop.stop_requested()) {
    try {
      store.migrate();
      logLine("info", "schéma prêt");
      return;
    } catch (const std::exception& e) {
      logLine("warn", "base indisponible, nouvel essai", e.what());
    }
    std::unique_lock lock(mutex);
    wakeUp.wait_for(lock, stop, std::chrono::seconds(3), [] { return false; });
  }
}
}  // namespace

int main() {
  const auto databaseUrl = env("DATABASE_URL", "");
  if (databaseUrl.empty()) {
    logLine("error", "DATABASE_URL est obligatoire");
    return EXIT_FAILURE;
  }

  // Bloqués avant la création des threads, qui héritent du masque : seul
  // sigwait() plus bas reçoit ces signaux.
  sigset_t signals;
  sigemptyset(&signals);
  sigaddset(&signals, SIGTERM);
  sigaddset(&signals, SIGINT);
  pthread_sigmask(SIG_BLOCK, &signals, nullptr);

  Metrics metrics;
  WikiClient wiki(env("WIKI_BASE_URL", "https://fr.wikipedia.org"));
  PostgresStore store(databaseUrl);

  httplib::Server app;
  registerRoutes(app, wiki, store, metrics);

  // Port séparé, pour ne pas exposer les métriques avec l'API.
  httplib::Server metricsServer;
  metricsServer.Get("/metrics", [&](const httplib::Request&, httplib::Response& res) {
    res.set_content(metrics.serialize(), "text/plain; version=0.0.4");
  });

  if (!app.bind_to_port("0.0.0.0", kHttpPort) ||
      !metricsServer.bind_to_port("0.0.0.0", kMetricsPort)) {
    logLine("error", "port déjà utilisé");
    return EXIT_FAILURE;
  }

  std::jthread migration([&](const std::stop_token& stop) { migrateWhenReady(stop, store); });
  std::jthread appThread([&] { app.listen_after_bind(); });
  std::jthread metricsThread([&] { metricsServer.listen_after_bind(); });
  app.wait_until_ready();
  metricsServer.wait_until_ready();
  logLine("info", "serveur démarré");

  int received = 0;
  sigwait(&signals, &received);
  logLine("info", "signal reçu, fin des requêtes en cours");
  app.stop();
  metricsServer.stop();
  return EXIT_SUCCESS;
}
