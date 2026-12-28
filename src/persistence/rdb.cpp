#include "rdb.hpp"

namespace miniredis::rdb {

constexpr std::string_view kEmptyRdbHex =
    "524544495330303131fa0972656469732d76657205372e322e30fa0a72656469732d626974"
    "73c040fa056374696d65c26d08bc65fa08757365642d6d656dc2b0c41000fa08616f662d62"
    "617365c000fff06e3bfec0ff5aa2";

// Decodes hexadecimal text into its corresponding binary bytes.
//
// Requires:
//   - hex contains valid hexadecimal characters.
//   - hex.size() is even.
//
// Ensures:
//   - Returns the decoded binary contents.
//   - The returned string contains hex.size() / 2 bytes.
static std::string decode_hex(std::string_view hex);

// Returns the binary contents of a valid empty RDB snapshot.
std::string empty_snapshot() { return decode_hex(kEmptyRdbHex); }

static std::string decode_hex(std::string_view hex) {
  std::string result;
  result.reserve(hex.size() / 2);

  for (std::size_t i = 0; i + 1 < hex.size(); i += 2) {
    unsigned int byte = 0;  // Store the decoded byte value
    std::from_chars(hex.data() + i, hex.data() + i + 2, byte, 16);
    result.push_back(static_cast<char>(byte));
  }

  return result;
}

}  // namespace miniredis::rdb