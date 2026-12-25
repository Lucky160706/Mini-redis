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

}  // namespace miniredis::resp

#endif  // RESP_HPP