#include "resp.hpp"

namespace miniredis::resp {

std::vector<std::string> parse_request(const std::string& request) {
  std::vector<std::string> args;

  std::size_t pos = 0;

  std::size_t line_end = request.find("\r\n", pos);

  // Parse the array header.
  const int num_elements = std::stoi(request.substr(1, line_end - 1));

  args.reserve(num_elements);

  // Move to the first bulk string header.
  pos = line_end + 2;

  for (int i = 0; i < num_elements; ++i) {
    // Parse the bulk string header.
    line_end = request.find("\r\n", pos);
    const int length = std::stoi(request.substr(pos + 1, line_end - pos - 1));

    // Append the payload to args.
    args.emplace_back(request, line_end + 2, length);

    // Move pos to the next bulk string.
    pos = line_end + length + 4;
  }

  return args;
}

ParseResult parse_next_request(std::string_view request) {
  std::vector<std::string> args;
  std::size_t pos = 0;

  // Validate the array prefix.
  if (request.empty()) {
    return {ParseStatus::INCOMPLETE, {}, 0};
  }

  std::size_t line_end = request.find("\r\n", pos);

  if (line_end == std::string_view::npos) {
    return {ParseStatus::INCOMPLETE, {}, 0};
  }

  // Parse the number of array elements
  std::size_t num_elements = 0;

  auto [ptr, ec] = std::from_chars(request.data() + pos + 1,
                                   request.data() + line_end, num_elements);

  if (ec != std::errc{} || ptr != request.data() + line_end ||
      num_elements == 0) {
    return {ParseStatus::INVALID, {}, 0};
  }

  // Move to the first bulk string header.
  pos = line_end + 2;

  // Parse each bulk string
  for (std::size_t i = 0; i < num_elements; ++i) {
    if (pos >= request.size()) {
      return {ParseStatus::INCOMPLETE, {}, 0};
    }

    if (request[pos] != '$') {
      return {ParseStatus::INVALID, {}, 0};
    }

    // Locate the end of the bulk string header.
    line_end = request.find("\r\n", pos);

    if (line_end == std::string_view::npos) {
      return {ParseStatus::INCOMPLETE, {}, 0};
    }

    // Parse the bulk string length.
    std::size_t length = 0;

    auto [length_ptr, length_ec] = std::from_chars(
        request.data() + pos + 1, request.data() + line_end, length);

    if (length_ec != std::errc{} || length_ptr != request.data() + line_end) {
      return {ParseStatus::INVALID, {}, 0};
    }

    // Move to the beginning of the payload.
    pos = line_end + 2;

    // Check whether the complete payload is available.
    if (length > request.size() - pos) {
      return {ParseStatus::INCOMPLETE, {}, 0};
    }

    const std::size_t payload_end = pos + length;

    // Check whether the trailing CRLF is available.
    if (request.size() - payload_end < 2) {
      return {ParseStatus::INCOMPLETE, {}, 0};
    }

    // Validate the trailing CRLF.
    if (request.substr(payload_end, 2) != "\r\n") {
      return {ParseStatus::INVALID, {}, 0};
    }

    // Append the complete payload.
    args.emplace_back(request.substr(pos, length));

    // Move to the next bulk string or command.
    pos = payload_end + 2;
  }

  return {ParseStatus::COMPLETE, std::move(args), pos};
}

std::string encode_bulk_string(const std::string& value) {
  return "$" + std::to_string(value.size()) + "\r\n" + value + "\r\n";
}

std::string encode_integer(int64_t value) {
  return ":" + std::to_string(value) + "\r\n";
}

std::string encode_array(const std::vector<std::string>& values) {
  std::string encoded_str = "*" + std::to_string(values.size()) + "\r\n";

  for (const std::string& value : values) {
    encoded_str += encode_bulk_string(value);
  }

  return encoded_str;
}

std::string encode_simple_string(const std::string& value) {
  return "+" + value + "\r\n";
}

std::string encode_stream_entries(const std::vector<StreamEntry>& entries) {
  std::string encoded_str = "*" + std::to_string(entries.size()) + "\r\n";

  for (const StreamEntry& entry : entries) {
    encoded_str +=
        "*2\r\n" + encode_bulk_string(std::to_string(entry.id.milliseconds) +
                                      "-" + std::to_string(entry.id.sequence));

    encoded_str += "*" + std::to_string(entry.fields.size() * 2) + "\r\n";

    for (const auto& field : entry.fields) {
      encoded_str += encode_bulk_string(field.first);
      encoded_str += encode_bulk_string(field.second);
    }
  }

  return encoded_str;
}

std::string encode_stream_read(const std::vector<StreamReadResult>& streams) {
  if (streams.empty()) {
    return "*-1\r\n";
  }

  std::string encoded_str = "*" + std::to_string(streams.size()) + "\r\n";

  for (const auto& [key, entries] : streams) {
    encoded_str += "*2\r\n";
    encoded_str += encode_bulk_string(key);
    encoded_str += encode_stream_entries(entries);
  }

  return encoded_str;
}

std::string encode_rdb_transfer(std::string_view binary_contents) {
  std::string response = "$" + std::to_string(binary_contents.size()) + "\r\n";

  response += binary_contents;

  return response;
}

std::string encode_subscribe_response(const std::string& channel,
                                      std::size_t count) {
  return "*3\r\n" + encode_bulk_string("subscribe") +
         encode_bulk_string(channel) + encode_integer(count);
}

std::string encode_subscription_response(const std::string& action,
                                         const std::string& channel,
                                         std::size_t count) {
  return "*3\r\n" + encode_bulk_string(action) + encode_bulk_string(channel) +
         encode_integer(count);
}

}  // namespace miniredis::resp