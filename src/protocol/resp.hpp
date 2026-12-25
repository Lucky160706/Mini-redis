#ifndef RESP_HPP
#define RESP_HPP

#include <string>
#include <vector>

namespace miniredis::resp {

// Parses a RESP array into command arguments.
//
// Parameters:
//   - request: A complete RESP-encoded request.
//
// Requires:
//   - request contains one valid RESP array of bulk strings.
//
// Modifies:
//   - Nothing.
//
// Ensures:
//   - Returns the decoded command and its arguments in order.
//   - Preserves the original payload bytes.
std::vector<std::string> parse_request(const std::string& request);

// Encodes a string as a RESP bulk string.
//
// Parameters:
//   - value: The string to encode.
//
// Requires:
//   - Nothing.
//
// Modifies:
//   - Nothing.
//
// Ensures:
//   - Returns a valid RESP bulk string containing value.
//   - Preserves the original payload bytes.
std::string encode_bulk_string(const std::string& value);

// Encodes an integer as a RESP integer.
//
// Parameters:
//   - value: The signed integer to encode.
//
// Requires:
//   - Nothing.
//
// Modifies:
//   - Nothing.
//
// Ensures:
//   - Returns a valid RESP integer representing value.
//   - Preserves the original integer's sign and magnitude.
std::string encode_integer(int64_t value);

// Encodes a sequence of strings as a RESP array.
//
// Parameters:
//   - values: The strings to encode.
//
// Requires:
//   - Nothing.
//
// Modifies:
//   - Nothing.
//
// Ensures:
//   - Returns a valid RESP array of bulk strings.
//   - Preserves the original element order.
//   - Returns "*0\r\n" if values is empty.
std::string encode_array(const std::vector<std::string>& values);

}  // namespace miniredis::resp

#endif  // RESP_HPP