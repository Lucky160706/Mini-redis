#ifndef REPLICATION_H
#define REPLICATION_H

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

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

// Represents a registered replica and its acknowledgement progress.
struct ReplicaConnection {
  std::shared_ptr<Socket> socket;
  std::uint64_t ack_offset = 0;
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

  // Appends an encoded command to the replication stream and
  // broadcasts it to registered replicas.
  //
  // Parameters:
  //   - request: The RESP-encoded replication command.
  //   - replication: The master's current replication state.
  //   - is_write: Whether the command represents a database write.
  //
  // Requires:
  //   - request represents a command in the replication stream.
  //
  // Ensures:
  //   - Advances the master offset by the encoded command size.
  //   - Updates the last write offset only for write commands.
  //   - Sends the request to every registered replica.
  //   - Does nothing if no replica is registered.
  //   - Serializes transmission with other propagation operations.
  //   - Does not wait for a response from the replica.
  //   - Removes the failed connection if transmission fails.
  void propagate(const std::string& request, ReplicationState& replication,
                 bool is_write = true);

  // Returns the current number of registered replicas.
  //
  // Ensures:
  //   - Returns the number of registered replica connections.
  //   - Provides thread-safe access to the replica count.
  //   - Does not modify the registered replica collection.
  std::size_t replica_count() const;

  // Updates the acknowledged replication offset of a registered replica.
  //
  // Parameters:
  //   - replica: The socket identifying the acknowledging replica.
  //   - offset: The replication offset reported by the replica.
  //
  // Requires:
  //   - replica represents a valid connection.
  //
  // Ensures:
  //   - Updates the matching replica's acknowledged offset.
  //   - Never decreases an existing acknowledged offset.
  //   - Does not modify unregistered replicas.
  //   - Notifies waiting threads when acknowledgement progress increases.
  //   - Provides thread-safe access to shared replica state.
  void acknowledge(const std::shared_ptr<Socket>& replica,
                   std::uint64_t offset);

  // Returns the number of replicas that have acknowledged
  // the specified replication offset.
  //
  // Parameters:
  //   - target_offset: The minimum required replication offset.
  //
  // Ensures:
  //   - Returns the number of qualifying registered replicas.
  //   - Provides thread-safe access to replica state.
  //   - Does not modify replica state.
  std::size_t count_acknowledged(std::uint64_t target_offset) const;

  // Requests acknowledgement offsets from all registered replicas.
  //
  // Parameters:
  //   - replication: The master's current replication state.
  //
  // Ensures:
  //   - Broadcasts REPLCONF GETACK * to registered replicas.
  //   - Advances the master replication stream offset.
  //   - Removes replicas whose transmissions fail.
  //   - Does not wait for acknowledgement responses.
  void request_acknowledgements(ReplicationState& replication);

  // Waits for replicas to acknowledge the latest propagated write.
  //
  // Parameters:
  //   - required_replicas: The requested number of acknowledgements.
  //   - timeout: The maximum acknowledgement waiting duration.
  //   - replication: The master's current replication state.
  //
  // Ensures:
  //   - Captures a fixed target write offset.
  //   - Requests acknowledgements when necessary.
  //   - Waits until enough replicas acknowledge or the timeout expires.
  //   - Returns the actual number of acknowledged replicas.
  //   - Allows replica workers to update acknowledgement state
  //     while the calling thread is waiting.
  std::size_t wait_for_acknowledgements(std::size_t required_replicas,
                                        std::chrono::milliseconds timeout,
                                        ReplicationState& replication);

 private:
  // Counts replicas that have acknowledged the target offset.
  //
  // Parameters:
  //   - target_offset: The minimum required replication offset.
  //
  // Requires:
  //   - The caller already holds mutex_.
  //
  // Ensures:
  //   - Returns the number of registered replicas whose
  //     ACK offsets are greater than or equal to target_offset.
  //   - Does not acquire mutex_.
  //   - Does not modify replica state.
  std::size_t count_acknowledged_locked(std::uint64_t target_offset) const;

  // Tracks the last propagated write offset because WAIT only checks write
  // commands + REPLCONF GETACK *
  std::uint64_t last_write_offset_ = 0;

  std::vector<std::shared_ptr<ReplicaConnection>> replicas_;

  mutable std::mutex mutex_;

  std::condition_variable cv_;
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