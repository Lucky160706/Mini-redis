#ifndef CONNECTION_H
#define CONNECTION_H

#include <memory>

#include "../commands/command.hpp"
#include "../config/config.hpp"
#include "../network/socket.hpp"
#include "../protocol/resp.hpp"
#include "../pubsub/pubsub.hpp"
#include "../replication/replication.hpp"
#include "../storage/store.hpp"

namespace miniredis {

// Processes an incoming connection from a client or downstream replica.
//
// Parameters:
//   - connection_socket: Shared ownership of the accepted socket.
//   - store: Shared database state.
//   - replication_state: Shared replication metadata.
//   - server_config: Read-only local server configuration.
//   - replication_manager: Manages downstream replicas and propagation.
//
// Receives commands, executes them, sends responses, and manages
// downstream replica registration when required.
void handle_connection(
    const std::shared_ptr<miniredis::Socket>& connection_socket,
    const std::shared_ptr<miniredis::Store>& store,
    const std::shared_ptr<miniredis::ReplicationState>& replication_state,
    const miniredis::ServerConfig& server_config,
    const std::shared_ptr<miniredis::ReplicationManager>& replication_manager,
    const std::shared_ptr<PubSubManager>& pubsub_manager,
    const ClientId client_id);

// Receives and applies commands from the upstream master.
//
// Parameters:
//   - upstream_socket: Exclusive ownership of the upstream connection.
//   - store: Shared local database state.
//   - replication_state: Shared replication metadata.
//   - server_config: Read-only local replica configuration.
//
// Requires a completed replication handshake.
// Applies propagated commands without sending normal command responses.
void handle_replication(Socket upstream_socket, std::shared_ptr<Store> store,
                        std::shared_ptr<ReplicationState> replication_state,
                        const ServerConfig& server_config);

}  // namespace miniredis

#endif  // CONNECTION_H