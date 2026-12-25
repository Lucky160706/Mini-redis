#include "command.hpp"

#include "../protocol/resp.hpp"

namespace miniredis {

std::string execute_command(const std::vector<std::string>& args) {
  if (args.empty()) {
    return "-ERR empty command\r\n";
  }
  const std::string& command = args[0];

  if (command == "PING") {
    return "+PONG\r\n";
  } else if (command == "ECHO" && args.size() == 2) {
    return resp::encode_bulk_string(args[1]);
  }

  return "-ERR unknown command\r\n";
}

}  // namespace miniredis