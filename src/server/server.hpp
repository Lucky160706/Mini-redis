#ifndef SERVER_H
#define SERVER_H

#include <cstdint>
#include <optional>
#include <thread>

#include "../config/config.hpp"
#include "../pubsub/pubsub.hpp"
#include "../replication/replication.hpp"
#include "../storage/store.hpp"

namespace miniredis {

// Configures the listening socket for incoming TCP connections.
// Returns true on success.
bool initialize_listener(miniredis::Socket& listen_socket, std::uint16_t port);

// Initializes the upstream connection when running as a replica.
// Returns true if initialization succeeds or is unnecessary.
bool initialize_replication(const ServerConfig& server_config,
                            std::optional<Socket>& upstream_socket);

// Accepts incoming connections and launches connection workers.
// Returns EXIT_FAILURE on an unrecoverable accept error.
int run_accept_loop(
    Socket& listen_socket, const ServerConfig& server_config,
    const std::shared_ptr<Store>& store,
    const std::shared_ptr<ReplicationState>& replication_state,
    const std::shared_ptr<ReplicationManager>& replication_manager,
    const std::shared_ptr<PubSubManager>& pubsub_manager);

// Launches a detached worker to process upstream replication commands.
//
// Parameters:
//   - upstream_socket: Transfers ownership of the upstream connection.
//   - store: Shared local database.
//   - replication_state: Shared replication metadata.
//   - server_config: Read-only replica configuration.
//
// Requires a completed replication handshake.
void start_replication_worker(
    Socket upstream_socket, const std::shared_ptr<Store>& store,
    const std::shared_ptr<ReplicationState>& replication_state,
    const ServerConfig& server_config);

}  // namespace miniredis

#endif  // SERVER_H