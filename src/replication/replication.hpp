#ifndef REPLICATION_H
#define REPLICATION_H

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>

#include "../config/config.hpp"
#include "../network/socket.hpp"
#include "../persistence/rdb.hpp"
#include "../protocol/resp.hpp"

namespace miniredis {

// Maintains the server's replication metadata.
struct ReplicationState {
  std::string replication_id = "8371b4fb1155b71f4a04d3e1bc3e18c4a990aeeb";
  std::atomic<std::uint64_t> offset{0};
};

// Manages downstream replica connections and command propagation.
class ReplicationManager {
 public:
  // Registers a replica connection after full synchronization.
  //
  // Requires:
  //    - The socket is valid and connected.
  //    - The FULLRESYNC response and RDB snapshot have been successfully
  //        transmitted.
  //
  // Ensures:
  //    - The manager holds shared ownership of the replica connection.
  //    - Registration is thread - safe.
  //    - Subsequent propagation operations can access the connection.
  void register_replica(std::shared_ptr<Socket> replica);

  // Removes the specified replica if it is currently registered.
  //
  // Requires: The supplied socket identifies the disconnecting replica.
  //
  // Ensures:
  //    - Removes the registered replica only if it matches the supplied
  //    connection.
  //    - Does not accidentally remove a newly registered replacement.
  //    - Releases the manager's ownership of the removed connection.
  void unregister_replica(const std::shared_ptr<Socket>& replica);

  // Broadcasts an encoded write command to all registered replicas.
  //
  // Requires:
  //   - request contains a complete RESP-encoded command.
  //
  // Ensures:
  //   - Sends the request to every registered replica.
  //   - Does nothing if no replica is registered.
  //   - Serializes transmission with other propagation operations.
  //   - Does not wait for a response from the replica.
  //   - Removes the failed connection if transmission fails.
  void propagate(const std::string& request);

  // Returns the current number of registered replicas.
  //
  // Ensures:
  //   - Returns the number of registered replica connections.
  //   - Provides thread-safe access to the replica count.
  //   - Does not modify the registered replica collection.
  std::size_t replica_count() const;

 private:
  std::vector<std::shared_ptr<Socket>> replica_sockets_;

  mutable std::mutex mutex_;
};

// Connects to the master and performs the initial replication handshake.
//
// Requires:
//   - upstream is valid and not connected.
//   - config represents a replica with a valid master endpoint.
//
// Ensures:
//   - Sends PING and validates PONG.
//   - Sends both REPLCONF commands and validates their responses.
//   - Sends PSYNC to request initial synchronization.
//   - Returns false if any required operation fails.
//   - Preserves the upstream connection on success.
bool initiate_handshake(Socket& upstream, const ServerConfig& configs);

}  // namespace miniredis

#endif  // REPLICATION_H