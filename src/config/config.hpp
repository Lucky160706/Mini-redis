#ifndef CONFIG_H
#define CONFIG_H

constexpr std::uint16_t kDefaultPort = 6379;

// Reprensents the replication role of a Redis server
enum class ServerRole {
  MASTER,  // Processes writes and propagates changes
  REPLICA  // Receives and applies changes from the master
};

struct ServerConfig {
  std::uint16_t port = kDefaultPort;

  ServerRole role = ServerRole::MASTER;
};

#endif  // CONFIG_H