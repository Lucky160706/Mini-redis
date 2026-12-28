#ifndef REPLICATION_H
#define REPLICATION_H

#include "../config/config.hpp"
#include "../network/socket.hpp"
#include "../protocol/resp.hpp"

namespace miniredis {

struct ReplicationState {
  std::string replication_id = "8371b4fb1155b71f4a04d3e1bc3e18c4a990aeeb";
  std::uint64_t offset = 0;
};

// Connects to the master and performs the initial replication handshake.
//
// Requires:
//   - upstream is valid and not connected.
//   - config represents a replica with a valid master endpoint.
//
// Ensures:
//   - Sends PING and both REPLCONF commands in order.
//   - Validates the master's response after each command.
//   - Returns true if all handshake operations succeed.
//   - Returns false if any operation fails.
//   - Preserves the upstream connection on success.
bool initiate_handshake(Socket& upstream, const ServerConfig& configs);

}  // namespace miniredis

#endif  // REPLICATION_H