#pragma once
#include <string_view>
bool has_whitespace(std::string_view s);
bool has_only_alpha(std::string_view s);
// Case-insensitive string comparison (ASCII)
bool iequals(std::string_view a, std::string_view b);
// True if `s` contains a control character (RFC 9.2: such input is rejected,
// it could manipulate the terminals of the players it is sent to)
bool has_control_chars(std::string_view s);
