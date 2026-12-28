#include "replication.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace miniredis {

static bool send_handshake_command(Socket& upstream,
                                   const std::vector<std::string>& args,
                                   std::string_view expected_response);

bool initiate_handshake(Socket& upstream, const ServerConfig& config) {
  if (!config.master.has_value() ||
      !upstream.connect(config.master->host, config.master->port)) {
    return false;
  }

  return send_handshake_command(upstream, {"PING"}, "+PONG\r\n") &&
         send_handshake_command(
             upstream,
             {"REPLCONF", "listening-port", std::to_string(config.port)},
             "+OK\r\n") &&
         send_handshake_command(upstream, {"REPLCONF", "capa", "psync2"},
                                "+OK\r\n") &&
         upstream.send_all(resp::encode_array({"PSYNC", "?", "-1"}));
}

static bool send_handshake_command(Socket& upstream,
                                   const std::vector<std::string>& args,
                                   std::string_view expected_response) {
  std::string request = resp::encode_array(args);

  if (!upstream.send_all(request)) {
    return false;
  }

  std::optional<std::string> response = upstream.receive_line();

  return response.has_value() && *response == expected_response;
}

}  // namespace miniredis