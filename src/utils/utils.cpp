#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstring>
#include <string_view>
#include <system_error>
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

// Check that `s` is well-formed UTF-8 (RFC 3629).
//
// UTF-8 writes each character's code point in 1 to 4 bytes. The first byte
// says how many bytes the character uses; each following byte starts with
// "10" (a "continuation" byte) and carries 6 more bits of the code point:
//
//   Code points          First byte   Following bytes
//   U+0000  - U+007F     0xxxxxxx     -               (ASCII)
//   U+0080  - U+07FF     110xxxxx     10xxxxxx
//   U+0800  - U+FFFF     1110xxxx     10xxxxxx x2
//   U+10000 - U+10FFFF   11110xxx     10xxxxxx x3
//
// Beyond the byte patterns, the decoded code point is also checked, because
// three kinds of sequence have valid patterns but are forbidden:
//   - overlong forms: a character written with more bytes than it needs
//     (0xC0 0xAF for "/"). Our filters look at bytes, so an overlong "\n"
//     or ESC would slip past them, while a lenient client could still
//     decode it as a real "\n" or ESC;
//   - code points above U+10FFFF, the last one Unicode defines;
//   - U+D800 to U+DFFF ("surrogates"), reserved for UTF-16's internals.
//
// Invalid UTF-8 must never be accepted: nlohmann::json::dump() throws on it,
// so a player name with an invalid byte would crash the server on LOOK.
bool is_valid_utf8(std::string_view s) {
  size_t i{0}; // start of the current character
  while (i < s.size()) {
    // unsigned: as a (signed) char, bytes >= 0x80 would be negative
    const auto byte{static_cast<unsigned char>(s[i])};

    // 1. The first byte gives the length of the character, the first bits of
    //    its code point, and the smallest code point that needs this many
    //    bytes (anything below `min` is an overlong form).
    size_t length{};
    char32_t code{};
    char32_t min{};
    if (byte < 0x80) { // 0xxxxxxx: ASCII, one byte, always valid
      ++i;
      continue;
    } else if ((byte & 0xE0) == 0xC0) { // 110xxxxx: keep the 5 low bits
      length = 2, code = byte & 0x1F, min = 0x80;
    } else if ((byte & 0xF0) == 0xE0) { // 1110xxxx: keep the 4 low bits
      length = 3, code = byte & 0x0F, min = 0x800;
    } else if ((byte & 0xF8) == 0xF0) { // 11110xxx: keep the 3 low bits
      length = 4, code = byte & 0x07, min = 0x10000;
    } else {
      // 10xxxxxx: a continuation byte with no first byte before it, or
      // 11111xxx (0xF8-0xFF): bytes that UTF-8 never uses
      return false;
    }

    // 2. All the announced bytes must be there. Checked before reading
    //    them, so the loop below never reads past the end of `s`.
    if (i + length > s.size()) {
      return false;
    }

    // 3. Each following byte must be 10xxxxxx; its 6 low bits are appended
    //    to the code point (shift left by 6, then add them).
    for (size_t k{1}; k < length; ++k) {
      const auto next{static_cast<unsigned char>(s[i + k])};
      if ((next & 0xC0) != 0x80) {
        return false;
      }
      code = (code << 6) | (next & 0x3F);
    }

    // 4. The decoded code point must be one UTF-8 allows (see above).
    const bool overlong{code < min};
    const bool too_large{code > 0x10FFFF};
    const bool surrogate{code >= 0xD800 && code <= 0xDFFF};
    if (overlong || too_large || surrogate) {
      return false;
    }
    i += length;
  }
  return true;
}

int parse_port(const char *text) {
  int port{};
  const char *end{text + std::strlen(text)};
  const auto [last, error] = std::from_chars(text, end, port);
  if (error != std::errc{} || last != end || port < 1 || port > 65535) {
    return -1;
  }
  return port;
}
