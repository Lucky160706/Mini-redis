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

// Initiates the replication handshake by connecting to the master
// and sending a RESP-encoded PING command.
//
// Parameters:
//   - upstream: The socket used to communicate with the master.
//   - master: The configured master endpoint.
//
// Requires:
//   - upstream is valid and not already connected.
//   - master contains a valid hostname and port.
//
// Ensures:
//   - Returns true if connection and PING transmission succeed.
//   - Returns false if either operation fails.
//   - Preserves the upstream connection on success.
bool initiate_handshake(Socket& upstream, const MasterEndpoint& master);

}  // namespace miniredis

#endif  // REPLICATION_H