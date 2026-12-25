#include "command.hpp"

#include "../protocol/resp.hpp"

namespace miniredis {

std::string execute_command(const std::vector<std::string>& args,
                            Store& store) {
  if (args.empty()) {
    return "-ERR empty command\r\n";
  }
  const std::string& command = args[0];

  if (command == "PING") {
    return "+PONG\r\n";

  } else if (command == "ECHO" && args.size() == 2) {
    return resp::encode_bulk_string(args[1]);

  } else if (command == "SET" && args.size() == 3) {
    store.set(args[1], args[2]);
    return "+OK\r\n";

  } else if (command == "SET" && args.size() == 5) {
    std::string option = args[3];

    // Normalize the expiration option.
    for (char& ch : option) {
      ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }

    const auto ttl = std::stoll(args[4]);

    if (args[3] == "PX") {
      // Converts to milliseconds.
      store.set(args[1], args[2], std::chrono::milliseconds(ttl));
    } else if (args[3] == "EX") {
      store.set(args[1], args[2], std::chrono::seconds(ttl));
    } else {
      return "-ERR syntax error\r\n";
    }

    return "+OK\r\n";

  } else if (command == "GET" && args.size() == 2) {
    const auto value = store.get(args[1]);

    if (!value.has_value()) {
      return "$-1\r\n";
    }
    return resp::encode_bulk_string(*value);

  } else if (command == "RPUSH" && args.size() >= 3) {
    const auto elements = std::span<const std::string>(args).subspan(2);
    const std::size_t list_length = store.rpush(args[1], elements);

    return resp::encode_integer(static_cast<int64_t>(list_length));

  } else if (command == "LRANGE" && args.size() == 4) {
    int64_t start = static_cast<int64_t>(std::stoll(args[2]));
    int64_t end = static_cast<int64_t>(std::stoll(args[3]));
    std::vector<std::string> values = store.lrange(args[1], start, end);

    return resp::encode_array(values);
  }

  return "-ERR unknown command\r\n";
}

}  // namespace miniredis