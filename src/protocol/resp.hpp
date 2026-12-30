#ifndef RESP_HPP
#define RESP_HPP

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "../storage/store.hpp"

namespace miniredis::resp {

enum class ParseStatus { COMPLETE, INCOMPLETE, INVALID };

struct ParseResult {
  ParseStatus status = ParseStatus::INCOMPLETE;  // Parsing outcome
  std::vector<std::string> args;                 // Parsed command arguments
  std::size_t bytes_consumed = 0;                // # of bytes belonging
                                                 // to complete command.
};

// Parses a complete RESP request into command arguments.
//
// Requires:
//   - request is a valid RESP array of bulk strings.
//
// Ensures:
//   - Returns the decoded arguments in their original order.
//   - Preserves the original payload bytes.
std::vector<std::string> parse_request(const std::string& request);

// Parses one RESP command from the beginning of the input.
// Returns the parsing status, arguments, and consumed byte count.
ParseResult parse_next_request(std::string_view request);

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

// Encodes results from one or more streams as a nested RESP array.
//
// Ensures:
//   - Encodes each stream as [key, [[id, [field, value, ...]], ...]].
//   - Encodes stream keys, entry IDs, fields, and values as bulk strings.
//   - Preserves stream order, entry order, and field-value order.
//   - Returns "*-1\r\n" if streams is empty.
//   - Does not modify the input streams.
std::string encode_stream_read(const std::vector<StreamReadResult>& streams);

// Encodes an RDB snapshot for replication transfer.
//
// Parameters:
//   - contents: The binary contents of an RDB snapshot.
//
// Ensures:
//   - Returns a length-prefixed binary payload.
//   - Preserves every byte of the supplied contents.
//   - Does not append a trailing CRLF.
std::string encode_rdb_transfer(std::string_view binary_contents);

// Encodes a subscription or unsubscription acknowledgement.
//
// Parameters:
//   - action: The acknowledgement type ("subscribe" or "unsubscribe").
//   - channel: The channel associated with the operation.
//   - count: The number of remaining channel subscriptions.
//
// Ensures:
//   - Returns a RESP array containing exactly three elements.
//   - Encodes the action and channel as RESP bulk strings.
//   - Encodes the subscription count as a RESP integer.
std::string encode_subscription_response(const std::string& action,
                                         const std::string& channel,
                                         std::size_t count);

}  // namespace miniredis::resp

#endif  // RESP_HPP