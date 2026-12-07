#include <algorithm>
#include <cctype>
#include <string_view>
bool has_whitespace(std::string_view s) {
  if (s.find_first_of(" \n\t\r\v\f") != std::string_view::npos) {
    return (true);
  }
  return (false);
}

bool has_only_alpha(std::string_view s) {
  if (s.empty()) {
    return (false);
  }
  return std::all_of(s.begin(), s.end(),
                     [](unsigned char c) { return std::isalpha(c) != 0; });
}

bool iequals(std::string_view a, std::string_view b) {
  return std::ranges::equal(a, b, [](unsigned char x, unsigned char y) {
    return std::tolower(x) == std::tolower(y);
  });
}

bool has_control_chars(std::string_view s) {
  return std::ranges::any_of(
      s, [](unsigned char c) { return std::iscntrl(c) != 0; });
}
