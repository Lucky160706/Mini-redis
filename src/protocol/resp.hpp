#ifndef RESP_HPP
#define RESP_HPP

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "../storage/store.hpp"

namespace miniredis::resp {

// Parses a complete RESP request into command arguments.
//
// Requires:
//   - request is a valid RESP array of bulk strings.
//
// Ensures:
//   - Returns the decoded arguments in their original order.
//   - Preserves the original payload bytes.
std::vector<std::string> parse_request(const std::string& request);

// Encodes a string as a RESP bulk string.
//
// Ensures:
//   - Returns "$<length>\r\n<value>\r\n".
//   - Preserves the original payload bytes.
std::string encode_bulk_string(const std::string& value);

// Encodes a signed integer as a RESP integer.
//
// Ensures:
//   - Returns ":<value>\r\n".
std::string encode_integer(int64_t value);

// Encodes a sequence of strings as a RESP array of bulk strings.
//
// Ensures:
//   - Preserves the original element order.
//   - Returns "*0\r\n" if values is empty.
std::string encode_array(const std::vector<std::string>& values);

// Encodes a string as a RESP simple string.
//
// Requires:
//   - value contains no '\r' or '\n'.
//
// Ensures:
//   - Returns "+<value>\r\n".
std::string encode_simple_string(const std::string& value);

// Encodes stream entries as a nested RESP array.
//
// Ensures:
//   - Encodes each entry as [id, [field, value, ...]].
//   - Preserves entry order and field-value order.
//   - Returns "*0\r\n" if entries is empty.
std::string encode_stream_entries(const std::vector<StreamEntry>& entries);

// Encodes stream read results as a nested RESP array.
//
// Ensures:
//   - Encodes the result as [[key, [[id, [field, value, ...]], ...]]].
//   - Encodes the stream key and entry IDs as bulk strings.
//   - Preserves entry order and field-value order.
//   - Returns "*-1\r\n" if entries is empty.
//   - Does not modify the key or entries.
std::string encode_stream_read(const std::string& key, const Stream& entries);

}  // namespace miniredis::resp

#endif  // RESP_HPP