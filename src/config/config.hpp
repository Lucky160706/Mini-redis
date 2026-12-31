#ifndef CONFIG_H
#define CONFIG_H

#include <cstdint>
#include <filesystem>
#include <fstream>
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

// Parses command-line arguments into a ServerConfig.
//
// Example:
//   ./your_program.sh --port 6380 --appendonly yes
//
// Parameters:
//   - argc: Number of command-line arguments.
//   - argv: Array of command-line arguments.
//
// Ensures:
//   - Starts with the default ServerConfig values.
//   - Overrides configuration values using the following flags:
//       --port           : Server listening port.
//       --replicaof      : Master endpoint and replica role.
//       --dir            : Data storage directory.
//       --dbfilename     : RDB filename.
//       --appendonly     : AOF enabled or disabled.
//       --appenddirname  : AOF directory name.
//       --appendfilename : AOF filename.
//       --appendfsync    : AOF synchronization policy.
//   - Preserves defaults for omitted flags.
//   - Ignores unrecognized arguments.
//   - Returns std::nullopt if a recognized flag is missing its value,
//     or if the port or master endpoint is invalid.
//   - Otherwise, returns the resulting ServerConfig.
std::optional<ServerConfig> parse_arguments(int argc, char** argv);

}  // namespace miniredis

#endif  // CONFIG_H
