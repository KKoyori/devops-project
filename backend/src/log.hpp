#pragma once

#include <iostream>
#include <nlohmann/json.hpp>
#include <string>
#include <syncstream>

// Écrit une ligne de log JSON sur la sortie standard.
inline void logLine(const std::string& level, const std::string& message,
                    const std::string& error = "") {
  nlohmann::json line{{"level", level}, {"message", message}};
  if (!error.empty()) line["error"] = error;
  std::osyncstream(std::cout) << line.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace)
                              << std::endl;
}
