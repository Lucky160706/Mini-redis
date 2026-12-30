#include "server.hpp"

#include <iostream>

#include "connection.hpp"

namespace miniredis {

// Configures the listening socket for incoming TCP connections.
// Returns true on success.
bool initialize_listener(Socket& listen_socket, std::uint16_t port) {
  if (!listen_socket.is_valid()) {
    std::perror("socket");
    return false;
  }

  // Configure address reuse.
  if (!listen_socket.enable_reuse_address()) {
    std::perror("setsockopt");
    return false;
  }

  // Bind the socket to the configured port.
  if (!listen_socket.bind(port)) {
    std::perror("bind");
    return false;
  }

  // Start listening for incoming connections.
  if (!listen_socket.listen(kBacklog)) {
    std::perror("listen");
    return false;
  }

  std::fprintf(stderr, "Listening on port %d\n", static_cast<int>(port));

  return true;
}

// Initializes the upstream connection when running as a replica.
// Returns true if initialization succeeds or is unnecessary.
bool initialize_replication(const ServerConfig& server_config,
                            std::optional<Socket>& upstream_socket) {
  if (server_config.role == ServerRole::MASTER) {
    return true;
  } else if (server_config.role == ServerRole::REPLICA) {
    if (!server_config.upstream_master.has_value()) {
      return false;
    }

    // Constructs the Socket in-place
    upstream_socket.emplace();

    // Check whether the underlying socket was created successfully.
    if (!upstream_socket->is_valid()) {
      std::perror("upstream socket");
      upstream_socket.reset();
      return false;
    }

    if (!initiate_handshake(*upstream_socket,
                            {server_config.listen_port, ServerRole::REPLICA,
                             server_config.upstream_master})) {
      std::cerr << "Replication handshake failed\n";
      upstream_socket.reset();
      return false;
    }
  }

  return true;
}

int run_accept_loop(
    Socket& listen_socket, const ServerConfig& server_config,
    const std::shared_ptr<Store>& store,
    const std::shared_ptr<ReplicationState>& replication_state,
    const std::shared_ptr<ReplicationManager>& replication_manager,
    const std::shared_ptr<PubSubManager>& pubsub_manager) {
  ClientId next_client_id = 1;

  // Continuously accept incoming client connections.
  while (true) {
    Socket connection_socket = listen_socket.accept();

    if (!connection_socket.is_valid()) {
      if (errno == EINTR) {
        continue;
      }

      std::perror("accept");
      return EXIT_FAILURE;
    }

    // Assigns a unique ID to each accepted connection, regardless of
    // subscription status.
    const ClientId client_id = next_client_id++;

    // Start a local worker thread to handle the accepted connection.
    // The remote peer may be a regular client or a replicas.
    std::thread connection_worker(
        handle_connection,
        std::make_shared<Socket>(std::move(connection_socket)), store,
        replication_state, server_config, replication_manager, pubsub_manager,
        client_id);

    // Allow the worker to execute independently.
    connection_worker.detach();
  }
}

void start_replication_worker(
    Socket upstream_socket, const std::shared_ptr<Store>& store,
    const std::shared_ptr<ReplicationState>& replication_state,
    const ServerConfig& server_config) {
  std::thread replication_worker(handle_replication, std::move(upstream_socket),
                                 store, replication_state, server_config);

  // Allow the replication worker to execute independently.
  replication_worker.detach();
}

}  // namespace miniredis