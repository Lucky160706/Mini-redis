
#include <cerrno>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "commands/command.hpp"
#include "config/config.hpp"
#include "network/socket.hpp"
#include "protocol/resp.hpp"
#include "replication/replication.hpp"
#include "server/connection.hpp"
#include "server/server.hpp"
#include "storage/store.hpp"

// Initializes the  server and

// Initializes the TCP server resources, accepts incoming connections
// and runs the connection accept loop.
//
// Ensures:
//   - Validates the server configuration before allocating resources.
//   - Initializes the TCP listener and shared server state.
//   - Establishes an upstream connection when running as a replica.
//   - Accepts incoming connections until an unrecoverable error occurs.
//
// Returns:
//   EXIT_FAILURE if server initialization or the accept loop fails.
int main(int argc, char** argv) {
  // 1. Parse and validate server configuration.
  const auto server_config =
      miniredis::parse_arguments(argc, argv);  // MASTER or REPLICA

  if (!server_config.has_value()) {
    std::cerr << "Invalid server configuration\n";
    return EXIT_FAILURE;
  }

  // 2. Initialize the TCP listening socket.
  miniredis::Socket listen_socket;

  if (!miniredis::initialize_listener(listen_socket,
                                      server_config->listen_port)) {
    return EXIT_FAILURE;
  }

  // 3. Initialize shared server state.
  auto store = std::make_shared<miniredis::Store>();

  auto replication_state = std::make_shared<miniredis::ReplicationState>();

  auto replication_manager = std::make_shared<miniredis::ReplicationManager>();

  // 4. Initialize the upstream replication connection.
  // The socket remains empty when running as a master.
  // The socket is constructed when running as a replica.
  std::optional<miniredis::Socket> upstream_socket;

  if (!miniredis::initialize_replication(*server_config, upstream_socket)) {
    return EXIT_FAILURE;
  }

  // 5. Launch the replication worker when running as a replica.
  if (upstream_socket.has_value()) {
    miniredis::start_replication_worker(std::move(*upstream_socket), store,
                                        replication_state, *server_config);

    upstream_socket.reset();
  }

  // 6. Run the server's connection accept loop.
  return miniredis::run_accept_loop(listen_socket, *server_config, store,
                                    replication_state, replication_manager);
}
