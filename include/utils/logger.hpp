#pragma once

#include <filesystem>
#include <format>
#include <fstream>
#include <nlohmann/json.hpp>
#include <string_view>
#include <utility>

enum class LogLevel { Debug, Info, Warning, Error, Critical };

// Structured logger (README "Server Logging"). Every entry is one JSON object
// on one line in the log file:
//   {"ts":"2026-12-08T14:52:58.123+01:00","level":"INFO","event":"command",
//    "player":"alice","command":"TAKE","args":"whey"}
// The same entry is printed in a readable form on the terminal: stdout for
// DEBUG and INFO, stderr for WARNING and above.
class Logger {
public:
  explicit Logger(const std::filesystem::path &filename);
  ~Logger() { m_logFile.close(); }
  Logger(const Logger &) = delete;
  Logger &operator=(const Logger &) = delete;
  Logger(Logger &&) = delete;
  Logger &operator=(Logger &&) = delete;

  // An entry of type `event`, with its own fields.
  void event(LogLevel level, std::string_view event,
             nlohmann::json fields = nlohmann::json::object());

  // Free text, for one-off messages: an entry of type "message".
  void log(LogLevel level, std::string_view message);
  template <typename... Args>
  void log(LogLevel level, std::format_string<Args...> fmt, Args &&...args) {
    log(level, std::format(fmt, std::forward<Args>(args)...));
  }

private:
  std::ofstream m_logFile;
};
