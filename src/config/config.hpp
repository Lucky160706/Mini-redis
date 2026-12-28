#ifndef CONFIG_H
#define CONFIG_H

#include <cstdint>
#include <optional>
#include <string>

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

  std::string dir = ".";

  std::string dbfilename = "dump.rdb";
};

#endif  // CONFIG_H