#include "utils/logger.hpp"
#include <array>
#include <chrono>
#include <ctime>
#include <format>
#include <iostream>
#include <print>
#include <string_view>
#include <unistd.h>

namespace {

constexpr std::string_view kReset = "\033[0m";
constexpr std::string_view kPurple = "\033[38;2;189;147;249m"; // #BD93F9
constexpr std::string_view kDim = "\033[38;2;98;114;164m";     // #6272A4

constexpr std::string_view levelToColor(LogLevel level) noexcept {
  switch (level) {
  case LogLevel::Debug:
    return "\033[90m"; // grey
  case LogLevel::Info:
    return "\033[32m"; // green
  case LogLevel::Warning:
    return "\033[33m"; // yellow
  case LogLevel::Error:
    return "\033[31m"; // red
  case LogLevel::Critical:
    return "\033[1;97;41m"; // white on red background
  }
  return "";
}

constexpr std::string_view levelToString(LogLevel level) noexcept {
  switch (level) {
  case LogLevel::Debug:
    return "DEBUG";
  case LogLevel::Info:
    return "INFO";
  case LogLevel::Warning:
    return "WARNING";
  case LogLevel::Error:
    return "ERROR";
  case LogLevel::Critical:
    return "CRITICAL";
  }
  return "UNKNOWN";
}

bool isError(LogLevel level) noexcept { return level >= LogLevel::Warning; }

bool colorEnabled(bool toStderr) {
  static const bool out = ::isatty(STDOUT_FILENO) != 0;
  static const bool err = ::isatty(STDERR_FILENO) != 0;
  return toStderr ? err : out;
}

// ISO 8601 local time with milliseconds: 2026-12-08T14:52:58.123+01:00
std::string currentTimestamp() {
  using namespace std::chrono;
  const auto now{system_clock::now()};
  const std::time_t seconds{system_clock::to_time_t(now)};
  const auto ms{duration_cast<milliseconds>(now.time_since_epoch()).count() %
                1000};

  std::tm local{};
  ::localtime_r(&seconds, &local);
  std::array<char, 32> date{};
  std::array<char, 8> zone{};
  std::strftime(date.data(), date.size(), "%Y-%m-%dT%H:%M:%S", &local);
  std::strftime(zone.data(), zone.size(), "%z", &local); // +0100
  const std::string_view z{zone.data()};
  return std::format("{}.{:03}{}:{}", date.data(), ms, z.substr(0, 3),
                     z.substr(3));
}

// Never throws: text that is not valid UTF-8 is replaced, not rejected.
template <typename Json> std::string toJson(const Json &value) {
  return value.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

} // namespace

Logger::Logger(const std::filesystem::path &filename)
    : m_logFile{filename, std::ios::app} {
  if (!m_logFile) {
    throw std::runtime_error{
        std::format("Error while opening the log file: {}", filename.string())};
  }
}

void Logger::event(LogLevel level, std::string_view event,
                   nlohmann::json fields) {
  const std::string timestamp{currentTimestamp()};
  const std::string_view name{levelToString(level)};

  nlohmann::ordered_json entry{
      {"ts", timestamp}, {"level", name}, {"event", event}};
  if (fields.is_object()) {
    for (auto &[key, value] : fields.items()) {
      if (key == "ts" || key == "level" || key == "event") {
        continue; // reserved: a field must not hide the entry's own data
      }
      entry[key] = std::move(value);
    }
  }
  // One line per entry, flushed so that `tail -f logfile` is live. At the
  // server's scale (a few commands per second) this costs nothing visible.
  m_logFile << toJson(entry) << '\n';
  m_logFile.flush();

  // Terminal: "[time] LEVEL event {fields}"
  const bool toStderr{isError(level)};
  std::ostream &out{toStderr ? std::cerr : std::cout};
  const std::string details{fields.empty() ? "" : toJson(fields)};
  if (colorEnabled(toStderr)) {
    std::print(out, "{}[{}] {}{}{} {}{} {}\n", kDim, timestamp,
               levelToColor(level), name, kPurple, event, kReset, details);
  } else {
    std::print(out, "[{}] {} {} {}\n", timestamp, name, event, details);
  }
}

void Logger::log(LogLevel level, std::string_view message) {
  // Older call sites end their messages with '\n'
  while (message.ends_with('\n') || message.ends_with('\r')) {
    message.remove_suffix(1);
  }
  event(level, "message", {{"msg", message}});
}
