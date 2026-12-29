#ifndef RDB_H
#define RDB_H

#include <charconv>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "../storage/store.hpp"

namespace miniredis::rdb {

constexpr std::string_view kEmptyRdbHex =
    "524544495330303131fa0972656469732d76657205372e322e30fa0a72656469732d626974"
    "73c040fa056374696d65c26d08bc65fa08757365642d6d656dc2b0c41000fa08616f662d62"
    "617365c000fff06e3bfec0ff5aa2";

constexpr int bits_per_byte = std::numeric_limits<std::uint8_t>::digits;

constexpr std::uint8_t PREFIX_MASK = 0b11000000;
constexpr std::uint8_t PAYLOAD_MASK = 0b00111111;

// RDB length encoding identifiers.
constexpr std::uint8_t LENGTH_6BIT = 0b00000000;
constexpr std::uint8_t LENGTH_14BIT = 0b01000000;
constexpr std::uint8_t LENGTH_32BIT = 0b10000000;
constexpr std::uint8_t LENGTH_64BIT = 0b10000001;

// RDB special integer encoding identifiers.
constexpr std::uint8_t ENCODING_INT8 = 0;
constexpr std::uint8_t ENCODING_INT16 = 1;
constexpr std::uint8_t ENCODING_INT32 = 2;

// Expected RDB header format.
constexpr std::string_view RDB_MAGIC = "REDIS";
constexpr std::size_t RDB_VERSION_SIZE = 4;
constexpr std::uint32_t RDB_SUPPORTED_VERSION = 11;

// Opcode identifying an auxiliary metadata entry.
constexpr std::uint8_t kRdbOpcodeAux = 0xFA;

constexpr std::uint8_t kRdbOpcodeSelectDb = 0xFE;
constexpr std::uint8_t kRdbOpcodeResizeDb = 0xFB;
constexpr std::uint8_t kRdbOpcodeExpireTimeMs = 0xFC;
constexpr std::uint8_t kRdbOpcodeExpireTime = 0xFD;
constexpr std::uint8_t kRdbOpcodeEof = 0xFF;

constexpr std::uint64_t kSupportedDatabaseIndex = 0;

constexpr std::uint8_t kRdbTypeString = 0x00;

constexpr std::uint64_t kMillisecondsPerSecond = 1000;

// Represents a decoded RDB length or special encoding identifier.
struct LengthResult {
  std::uint64_t value;
  bool is_encoded;
};

struct RdbEntry {
  std::string key;
  std::string value;
  std::optional<std::uint64_t> expires_at_ms;
};

struct RdbSnapshot {
  std::uint32_t version;
  std::vector<RdbEntry> entries;
};

struct ResizeInfo {
  std::uint64_t key_count;
  std::uint64_t expiry_count;
};

// Returns the binary contents of a valid empty RDB snapshot.
std::string empty_snapshot();

// Reads the entire RDB file into a binary-safe string.
//
// Parameters:
//   - path: The filesystem path to the RDB file.
//
// Ensures:
//   - Returns the complete binary contents of an existing file.
//   - Returns std::nullopt if the file does not exist.
//   - Preserves all bytes, including embedded null bytes.
//   - Does not modify the file.
//
// Throws:
//   - std::runtime_error if an existing file cannot be read.
std::optional<std::string> read_file(const std::filesystem::path& path);

// Restores decoded RDB entries into the storage engine.
//
// Parameters:
//   - snapshot: The decoded RDB snapshot.
//   - store: The destination storage engine.
//
// Ensures:
//   - Restores all non-expired entries into the store.
//   - Preserves keys without expiration.
//   - Converts absolute expiration timestamps into remaining TTLs.
//   - Skips entries that have already expired.
//   - Does not modify the supplied snapshot.
void restore_snapshot(const RdbSnapshot& snapshot, Store& store);

class RdbParser {
 public:
  // Creates a parser that owns the supplied binary contents.
  //
  // Parameters:
  //   - data: The complete binary contents of an RDB file.
  //
  // Ensures:
  //   - Transfers the supplied contents into the parser.
  //   - Initializes the parsing position to zero.
  explicit RdbParser(std::string data);

  // Parses the complete RDB contents into a database snapshot.
  //
  // Requires:
  //   - The parser has not previously consumed its contents.
  //
  // Ensures:
  //   - Reads and validates the RDB header.
  //   - Consumes auxiliary metadata.
  //   - Decodes all supported database entries.
  //   - Consumes the EOF marker and checksum.
  //   - Returns the decoded snapshot.
  //
  // Throws:
  //   - std::runtime_error for invalid or unsupported RDB contents.
  RdbSnapshot parse();

 private:
  std::string data_;
  std::size_t position_;

  // ==========================
  // Binary parsing primitives
  // ==========================

  // Returns the next unread byte without consuming it.
  //
  // Requires:
  //   - At least one unread byte remains.
  //
  // Ensures:
  //   - Returns the next byte as an unsigned 8-bit integer.
  //   - Does not modify position_ or data_.
  std::uint8_t peek_byte() const;

  // Reads and consumes the next byte.
  //
  // Requires:
  //   - At least one unread byte remains.
  //
  // Ensures:
  //   - Returns the next byte as an unsigned 8-bit integer.
  //   - Advances position_ by one.
  std::uint8_t read_byte();

  // Reads and consumes a sequence of raw bytes.
  //
  // Parameters:
  //   - count: The number of bytes to read.
  //
  // Requires:
  //   - At least count unread bytes remain.
  //
  // Ensures:
  //   - Returns exactly count bytes.
  //   - Advances position_ by count.
  //   - Preserves embedded null bytes.
  std::string read_bytes(std::size_t count);

  // Reads and decodes a little-endian unsigned integer.
  //
  // Parameters:
  //   - count: The number of bytes representing the integer.
  //
  // Requires:
  //   - count is between 1 and 8.
  //   - At least count unread bytes remain.
  //
  // Ensures:
  //   - Returns the decoded unsigned integer.
  //   - Advances position_ by count.
  std::uint64_t read_uint_le(std::size_t count);

  // Reads and decodes a big-endian unsigned integer.
  //
  // Parameters:
  //   - count: The number of bytes representing the integer.
  //
  // Requires:
  //   - count is between 1 and 8.
  //   - At least count unread bytes remain.
  //
  // Ensures:
  //   - Returns the decoded unsigned integer.
  //   - Advances position_ by count.
  std::uint64_t read_uint_be(std::size_t count);

  // ==========================
  // RDB encoding primitives
  // ==========================

  // Decodes an RDB length or special string encoding identifier.
  //
  // Requires:
  //   - The cursor points to a valid length-encoded field.
  //   - Sufficient unread bytes remain for the encoding.
  //
  // Ensures:
  //   - Returns the decoded length or encoding identifier.
  //   - Indicates whether special string encoding is used.
  //   - Advances position_ past the length-encoded field.
  LengthResult read_length();

  // Decodes and consumes an RDB string-encoded field.
  //
  // Requires:
  //   - The cursor points to a valid string-encoded field.
  //   - Sufficient unread bytes remain.
  //
  // Ensures:
  //   - Returns the decoded value as a std::string.
  //   - Supports regular strings and signed integer encodings.
  //   - Preserves embedded null bytes in regular strings.
  //   - Advances position_ past the entire encoded field.
  //
  // Throws:
  //   - std::runtime_error for unsupported string encodings.
  std::string read_string();

  // ==========================
  // High-level parsing methods
  // ==========================

  // Reads and validates the RDB file header.
  //
  // Requires:
  //   - position_ is zero.
  //   - At least nine unread bytes remain.
  //
  // Ensures:
  //   - Validates the RDB magic string.
  //   - Returns the numeric RDB version.
  //   - Advances position_ past the nine-byte header.
  //
  // Throws:
  //   - std::runtime_error for an invalid or unsupported header.
  std::uint32_t read_header();

  // Consumes consecutive RDB auxiliary metadata entries.
  //
  // Requires:
  //   - The RDB header has already been parsed.
  //   - The cursor points to the next section opcode.
  //
  // Ensures:
  //   - Consumes all consecutive auxiliary metadata entries.
  //   - Decodes each metadata name and value.
  //   - Leaves position_ at the first non-metadata opcode.
  //   - Does not consume the next section opcode.
  void read_metadata();

  // Reads and validates the database selector.
  //
  // Requires:
  //   - The cursor points to a SELECTDB opcode.
  //
  // Ensures:
  //   - Consumes the database selector and its index.
  //   - Returns the decoded database index.
  //
  // Throws:
  //   - std::runtime_error for an invalid or unsupported database.
  std::uint64_t read_database_selector();

  // Reads the database resize information.
  //
  // Requires:
  //   - The cursor points to a RESIZEDB opcode.
  //
  // Ensures:
  //   - Consumes the opcode and both length-encoded counts.
  //   - Returns the key count and expiration count.
  //
  // Throws:
  //   - std::runtime_error for invalid resize information.
  ResizeInfo read_resize_info();

  // Reads an optional expiration timestamp for the next entry.
  //
  // Requires:
  //   - The cursor points to an expiration opcode or value type.
  //
  // Ensures:
  //   - Returns the absolute Unix expiration in milliseconds.
  //   - Returns std::nullopt if no expiration is present.
  //   - Consumes the expiration field if present.
  //   - Leaves the value type byte unread.
  std::optional<std::uint64_t> read_expiration();

  // Reads and decodes a single RDB database entry.
  //
  // Requires:
  //   - The cursor points to an expiration opcode or value type.
  //
  // Ensures:
  //   - Returns the decoded key, value and optional expiration.
  //   - Advances position_ past the complete database entry.
  //
  // Throws:
  //   - std::runtime_error for an unsupported value type.
  RdbEntry read_entry();

  // Reads the entries belonging to the supported database.
  //
  // Requires:
  //   - The cursor points to a SELECTDB opcode.
  //
  // Ensures:
  //   - Reads the database selector.
  //   - Consumes optional resize information.
  //   - Returns all decoded database entries.
  //   - Leaves the EOF opcode unread.
  //
  // Throws:
  //   - std::runtime_error for unsupported database contents.
  std::vector<RdbEntry> read_database();
};

}  // namespace miniredis::rdb

#endif  // RDB_H