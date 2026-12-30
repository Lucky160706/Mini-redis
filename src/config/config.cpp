#include "config.hpp"

#include <charconv>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace miniredis {

// Parses a TCP port and returns std::nullopt if the value is invalid.
//
// Parameters:
//   - value: The string representation of the port.
//
// Ensures:
//   - Returns a port in the range [1, 65535] on success.
//   - Rejects partially parsed or out-of-range values.
//   - Returns std::nullopt on failure.
static std::optional<std::uint16_t> parse_port(const std::string& value);

// Parses a master endpoint from a "host port" argument.
//
// Parameters:
//   - value: A string in the format "<MASTER_HOST> <MASTER_PORT>".
//
// Ensures:
//   - Returns a MasterEndpoint containing the hostname and validated port
//     on success.
//   - Returns std::nullopt if the input format or port is invalid.
//   - Does not establish a network connection.
static std::optional<MasterEndpoint> parse_master_endpoint(
    const std::string& value);

std::optional<ServerConfig> parse_arguments(int argc, char** argv) {
  ServerConfig server_config;

  for (int i = 1; i < argc; ++i) {
    std::string_view arg = argv[i];

    if (arg == "--port") {
      // Ensure the flag is followed by a value.
      if (i + 1 >= argc) {
        return std::nullopt;
      }

      const std::string port_str = argv[++i];

      std::optional<std::uint16_t> port = parse_port(port_str);

      if (!port.has_value()) {
        return std::nullopt;
      }

      server_config.listen_port = *port;
    } else if (arg == "--replicaof") {
      if (i + 1 >= argc) {
        return std::nullopt;
      }

      server_config.upstream_master = parse_master_endpoint(argv[++i]);

      if (!server_config.upstream_master.has_value()) {
        return std::nullopt;
      }

      server_config.role = ServerRole::REPLICA;
    } else if (arg == "--dir") {
      if (i + 1 >= argc) {
        return std::nullopt;
      }

      server_config.dir = argv[++i];
    } else if (arg == "--dbfilename") {
      if (i + 1 >= argc) {
        return std::nullopt;
      }

      server_config.dbfilename = argv[++i];
    } else if (arg == "--appendonly") {
      if (i + 1 >= argc) {
        return std::nullopt;
      }

      server_config.appendonly = argv[++i];
    } else if (arg == "--appenddirname") {
      if (i + 1 >= argc) {
        return std::nullopt;
      }

      server_config.appenddirname = argv[++i];
    } else if (arg == "--appendfilename") {
      if (i + 1 >= argc) {
        return std::nullopt;
      }

      server_config.appendfilename = argv[++i];
    } else if (arg == "--appendfsync") {
      if (i + 1 >= argc) {
        return std::nullopt;
      }

      server_config.appendfsync = argv[++i];
    }
  }

  return server_config;
}

static std::optional<std::uint16_t> parse_port(const std::string& port_str) {
  int port = 0;

  const auto [ptr, ec] =
      std::from_chars(port_str.data(), port_str.data() + port_str.size(), port);

  if (ec != std::errc{} || ptr != port_str.data() + port_str.size() ||
      port <= 0 || port > 65535) {
    return std::nullopt;
  }

  return static_cast<std::uint16_t>(port);
}

static std::optional<MasterEndpoint> parse_master_endpoint(
    const std::string& value) {
  const auto pos = value.find(' ');

  if (pos == std::string::npos) {
    return std::nullopt;
  }

  std::string host = value.substr(0, pos);
  std::string port_str = value.substr(pos + 1);

  if (host.empty()) {
    return std::nullopt;
  }

  const auto port = parse_port(port_str);

  if (!port.has_value()) {
    return std::nullopt;
  }

  return MasterEndpoint{host, *port};
}

}  // namespace miniredis
