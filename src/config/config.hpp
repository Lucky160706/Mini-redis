#ifndef CONFIG_H
#define CONFIG_H

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

namespace miniredis {

constexpr std::uint16_t kDefaultPort = 6379;

// Reprensents the replication role of a Redis server
enum class ServerRole {
  MASTER,  // Processes writes and propagates changes
  REPLICA  // Receives and applies changes from the master
};

struct MasterEndpoint {
  std::string host;    // Master hostname or IP address
  std::uint16_t port;  // Master listening port
};

struct ServerConfig {
  std::uint16_t listen_port = kDefaultPort;

  ServerRole role = ServerRole::MASTER;

  std::optional<MasterEndpoint> upstream_master = std::nullopt;

  std::string dir = std::filesystem::current_path().string();

  std::string dbfilename = "dump.rdb";

  std::string appendonly = "no";

  std::string appenddirname = "appendonlydir";

  std::string appendfilename = "appendonly.aof";

  std::string appendfsync = "everysec";
};

// Parses command-line arguments into the server configuration.
//
// Parameters:
//   - argc: The number of command-line arguments.
//   - argv: The array of command-line argument strings.
//
// Ensures:
//   - Uses port 6379 when no custom port is provided.
//   - Uses the specified port when --port is provided.
//   - Returns std::nullopt if the configuration is invalid.
std::optional<ServerConfig> parse_arguments(int argc, char** argv);

}  // namespace miniredis

#endif  // CONFIG_H
