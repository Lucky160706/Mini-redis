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
  } else if (command == "GET" && args.size() == 2) {
    const auto value = store.get(args[1]);

    if (!value.has_value()) {
      return "$-1\r\n";
    }
    return resp::encode_bulk_string(*value);
  }

  return "-ERR unknown command\r\n";
}

}  // namespace miniredis