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

}  // namespace miniredis::resp