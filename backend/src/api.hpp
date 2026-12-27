#pragma once

#include <httplib.h>

#include "metrics.hpp"
#include "store.hpp"
#include "wiki.hpp"

// Déclare les routes de l'application sur le serveur.
void registerRoutes(httplib::Server& server, CardSource& cards, Collections& collections,
                    Metrics& metrics);
