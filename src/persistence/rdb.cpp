#include "rdb.hpp"

namespace miniredis::rdb {

// Prefix for specially encoded values.
constexpr std::uint8_t SPECIAL_ENCODING = 0b11000000;

// Common prefix for 32-bit and 64-bit length encodings.
constexpr std::uint8_t EXTENDED_LENGTH = 0b10000000;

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

std::optional<std::string> read_file(const std::filesystem::path& path) {
  // Open the file in binary mode and position at EOF.
  std::ifstream file(path, std::ios::binary | std::ios::ate);

  if (!file.is_open()) {
    std::error_code ec;
    const bool exists = std::filesystem::exists(path, ec);

    if (!ec && !exists) {
      return std::nullopt;
    }

    throw std::runtime_error("Failed to open RDB file");
  }

  // Determine the file size.
  const std::streampos file_size = file.tellg();

  if (file_size < 0) {
    throw std::runtime_error("Failed to determine file size");
  }

  // Ensure the file size fits both the string and read operation.
  const auto size =
      static_cast<std::uintmax_t>(static_cast<std::streamoff>(file_size));

  std::string data;

  if (size > data.max_size() ||
      size > std::numeric_limits<std::streamsize>::max()) {
    throw std::runtime_error("RDB file is too large");
  }

  // Preallocate writable storage.
  data.resize(static_cast<std::size_t>(size));

  // Move the reading position back to the beginning.
  file.seekg(0, std::ios::beg);

  if (!file) {
    throw std::runtime_error("Failed to seek RDB file");
  }

  // Read raw bytes directly into the string buffer.
  if (!file.read(data.data(), static_cast<std::streamsize>(size))) {
    throw std::runtime_error("Failed to read RDB file");
  }

  return data;
}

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

// Restores all non-expired RDB entries into the storage engine.
void restore_snapshot(const RdbSnapshot& snapshot, Store& store) {
  for (const RdbEntry& entry : snapshot.entries) {
    std::optional<std::chrono::milliseconds> ttl = std::nullopt;

    if (entry.expires_at_ms.has_value()) {
      const auto now_ms = static_cast<std::uint64_t>(
          std::chrono::duration_cast<std::chrono::milliseconds>(
              std::chrono::system_clock::now().time_since_epoch())
              .count());

      if (*entry.expires_at_ms <= now_ms) {
        continue;
      }

      ttl = std::chrono::milliseconds(*entry.expires_at_ms - now_ms);
    }

    store.set(entry.key, entry.value, ttl);
  }
}

RdbParser::RdbParser(std::string data)
    : data_(std::move(data)), position_(0) {};

std::uint8_t RdbParser::read_byte() {
  const std::uint8_t byte = peek_byte();
  ++position_;
  return byte;
}

std::string RdbParser::read_bytes(std::size_t count) {
  std::string result = data_.substr(position_, count);
  position_ += count;

  return result;
}

std::uint64_t RdbParser::read_uint_le(std::size_t count) {
  std::uint64_t result = 0;

  for (std::size_t i = 0; i < count; ++i) {
    result |= static_cast<std::uint64_t>(read_byte()) << (i * bits_per_byte);
  }

  return result;
}

std::uint64_t RdbParser::read_uint_be(std::size_t count) {
  std::uint64_t result = 0;

  for (std::size_t i = count; i > 0; --i) {
    result |= static_cast<std::uint64_t>(read_byte()) << (i * bits_per_byte);
  }

  return result;
}

// Reads and decodes an RDB length or special encoding identifier.
LengthResult RdbParser::read_length() {
  const std::uint8_t first_byte = read_byte();
  const std::uint8_t prefix = first_byte & PREFIX_MASK;
  const std::uint8_t payload = first_byte & PAYLOAD_MASK;

  switch (prefix) {
    case LENGTH_6BIT:
      return {payload, false};

    case LENGTH_14BIT:
      return {
          (static_cast<std::uint64_t>(payload) << bits_per_byte) | read_byte(),
          false};

    case EXTENDED_LENGTH:
      switch (first_byte) {
        case LENGTH_32BIT:
          return {read_uint_be(sizeof(std::uint32_t)), false};

        case LENGTH_64BIT:
          return {read_uint_be(sizeof(std::uint64_t)), false};

        default:
          throw std::runtime_error("Invalid extended length");
      }

    case SPECIAL_ENCODING:
      return {payload, true};

    default:
      throw std::runtime_error("Invalid length encoding");
  }
}

std::string RdbParser::read_string() {
  const LengthResult length = read_length();

  if (!length.is_encoded) {
    return read_bytes(length.value);
  }

  switch (length.value) {
    case ENCODING_INT8:
      return std::to_string(
          static_cast<std::int8_t>(read_uint_le(sizeof(std::int8_t))));

    case ENCODING_INT16:
      return std::to_string(
          static_cast<std::int16_t>(read_uint_le(sizeof(std::int16_t))));

    case ENCODING_INT32:
      return std::to_string(
          static_cast<std::int32_t>(read_uint_le(sizeof(std::int32_t))));

    default:
      throw std::runtime_error("Unsupported string encoding");
  }
}

std::uint8_t RdbParser::peek_byte() const {
  return static_cast<std::uint8_t>(data_[position_]);
}

std::uint32_t RdbParser::read_header() {
  const std::string magic = read_bytes(RDB_MAGIC.size());

  if (magic != RDB_MAGIC) {
    throw std::runtime_error("Invalid RDB magic string");
  }

  const std::string version_string = read_bytes(RDB_VERSION_SIZE);

  if (version_string.find_first_not_of("0123456789") != std::string::npos) {
    throw std::runtime_error("Invalid RDB version format");
  }

  const auto version = static_cast<std::uint32_t>(std::stoul(version_string));

  if (version != RDB_SUPPORTED_VERSION) {
    throw std::runtime_error("Unsupported RDB version");
  }

  return version;
}

// Consumes consecutive RDB auxiliary metadata entries.
void RdbParser::read_metadata() {
  while (peek_byte() == kRdbOpcodeAux) {
    read_byte();    // Consume the AUX opcode.
    read_string();  // Consume the metadata name.
    read_string();  // Consume the metadata value.
  }
}

std::uint64_t RdbParser::read_database_selector() {
  if (read_byte() != kRdbOpcodeSelectDb) {
    throw std::runtime_error("Invalid database selector");
  }

  const LengthResult length = read_length();

  if (length.is_encoded) {
    throw std::runtime_error("Invalid database index encoding");
  }

  if (length.value != kSupportedDatabaseIndex) {
    throw std::runtime_error("Unsupported database index");
  }

  return length.value;
}

ResizeInfo RdbParser::read_resize_info() {
  if (read_byte() != kRdbOpcodeResizeDb) {
    throw std::runtime_error("Invalid RESIZEDB opcode");
  }

  const LengthResult key_count = read_length();
  const LengthResult expiry_count = read_length();

  if (key_count.is_encoded || expiry_count.is_encoded) {
    throw std::runtime_error("Invalid resize count encoding");
  }

  if (expiry_count.value > key_count.value) {
    throw std::runtime_error("Invalid expiration count");
  }

  return {key_count.value, expiry_count.value};
}

// Reads an optional expiration timestamp in Unix milliseconds.
std::optional<std::uint64_t> RdbParser::read_expiration() {
  const std::uint8_t opcode = peek_byte();

  switch (opcode) {
    case kRdbOpcodeExpireTimeMs:
      read_byte();
      return read_uint_le(sizeof(std::uint64_t));

    case kRdbOpcodeExpireTime:
      read_byte();
      return read_uint_le(sizeof(std::uint32_t)) * kMillisecondsPerSecond;

    default:
      return std::nullopt;
  }
}

RdbEntry RdbParser::read_entry() {
  const auto expires_at_ms = read_expiration();

  const std::uint8_t type = read_byte();

  if (type != kRdbTypeString) {
    throw std::runtime_error("Unsupported RDB value type");
  }

  std::string key = read_string();
  std::string value = read_string();

  return {std::move(key), std::move(value), expires_at_ms};
}

// Reads the entries belonging to the supported database.
std::vector<RdbEntry> RdbParser::read_database() {
  read_database_selector();

  std::vector<RdbEntry> entries;

  // Consume optional resize information.
  if (peek_byte() == kRdbOpcodeResizeDb) {
    read_resize_info();
  }

  // Read entries until reaching the EOF opcode.
  while (peek_byte() != kRdbOpcodeEof) {
    if (peek_byte() == kRdbOpcodeSelectDb) {
      throw std::runtime_error("Multiple databases are unsupported");
    }

    entries.push_back(read_entry());
  }

  return entries;
}

// Parses the complete RDB contents into a database snapshot.
RdbSnapshot RdbParser::parse() {
  const std::uint32_t version = read_header();

  read_metadata();

  std::vector<RdbEntry> entries;

  if (peek_byte() == kRdbOpcodeSelectDb) {
    entries = read_database();
  }

  if (read_byte() != kRdbOpcodeEof) {
    throw std::runtime_error("Expected RDB EOF opcode");
  }

  // Consume the 8-byte checksum.
  read_uint_le(sizeof(std::uint64_t));

  return {version, std::move(entries)};
}

}  // namespace miniredis::rdb