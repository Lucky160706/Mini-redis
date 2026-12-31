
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
#include "persistence/aof.hpp"
#include "persistence/rdb.hpp"
#include "protocol/resp.hpp"
#include "pubsub/pubsub.hpp"
#include "replication/replication.hpp"
#include "server/connection.hpp"
#include "server/server.hpp"
#include "storage/store.hpp"

using namespace miniredis;

// Loads and restores the configured RDB file.
//
// Parameters:
//   - config: The server's current configuration.
//   - store: The destination storage engine.
//
// Ensures:
//   - Loads the configured RDB file if it exists.
//   - Restores all non-expired database entries.
//   - Leaves the store unchanged if the file does not exist.
//
// Throws:
//   - std::runtime_error for unreadable or invalid RDB contents.
static void load_rdb(const ServerConfig& config, Store& store);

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
  const auto server_config = parse_arguments(argc, argv);  // MASTER or REPLICA

  if (!server_config.has_value()) {
    std::cerr << "Invalid server configuration\n";
    return EXIT_FAILURE;
  }

  // 2. Initialize the append-only directory if AOF is enabled.
  initialize_aof(server_config.value());

  // 3. Initialize shared server state.
  auto store = std::make_shared<Store>();

  auto replication_state = std::make_shared<ReplicationState>();

  auto replication_manager = std::make_shared<ReplicationManager>();

  auto pubsub_manager = std::make_shared<PubSubManager>();

  // 4. Restore persisted database contents.
  try {
    if (server_config->appendonly == "yes") {
      if (!load_aof(*server_config, *store)) {
        std::cerr << "Failed to load AOF\n";
        return EXIT_FAILURE;
      }
    } else {
      load_rdb(*server_config, *store);
    }
    load_rdb(*server_config, *store);
  } catch (const std::exception& e) {
    std::cerr << "Failed to load RDB: " << e.what() << '\n';
    return EXIT_FAILURE;
  }

  // 5. Initialize the TCP listening socket.
  Socket listen_socket;

  if (!initialize_listener(listen_socket, server_config->listen_port)) {
    return EXIT_FAILURE;
  }

  // 6. Initialize the upstream replication connection.
  // The socket remains empty when running as a master.
  // The socket is constructed when running as a replica.
  std::optional<Socket> upstream_socket;

  if (!initialize_replication(*server_config, upstream_socket)) {
    return EXIT_FAILURE;
  }

  // 7. Launch the replication worker when running as a replica.
  if (upstream_socket.has_value()) {
    start_replication_worker(std::move(*upstream_socket), store,
                             replication_state, *server_config);

    upstream_socket.reset();
  }

  // 8. Run the server's connection accept loop.
  return run_accept_loop(listen_socket, *server_config, store,
                         replication_state, replication_manager,
                         pubsub_manager);
}

static void load_rdb(const ServerConfig& config, Store& store) {
  const std::filesystem::path rdb_path =
      std::filesystem::path(config.dir) / config.dbfilename;

  auto contents = rdb::read_file(rdb_path);

  if (!contents.has_value()) {
    return;
  }

  rdb::RdbParser parser(std::move(*contents));

  const rdb::RdbSnapshot snapshot = parser.parse();

  rdb::restore_snapshot(snapshot, store);
}
