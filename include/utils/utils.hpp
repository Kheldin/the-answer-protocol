#pragma once
#include <string_view>
bool has_whitespace(std::string_view s);
bool has_only_alpha(std::string_view s);
// Case-insensitive string comparison (ASCII)
bool iequals(std::string_view a, std::string_view b);
// True if `s` contains a control character (RFC 9.2: such input is rejected,
// it could manipulate the terminals of the players it is sent to)
bool has_control_chars(std::string_view s);
// True if `s` is well-formed UTF-8: correct byte sequences, and no overlong
// forms, UTF-16 surrogates or code points above U+10FFFF (RFC 3629).
// Every line received is checked with it, as the protocol requires UTF-8.
bool is_valid_utf8(std::string_view s);
// The port number written in `text` (1 to 65535), or -1 if it is not one
int parse_port(const char *text);
