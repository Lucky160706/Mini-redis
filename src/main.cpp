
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
#include "storage/store.hpp"

constexpr int kBacklog = 16;
constexpr std::size_t kBufferSize = 1024;

// Parses command-line arguments into the server configuration.
//
// Parameters:
//   - argc: The number of command-line arguments.
//   - argv: The array of command-line argument strings.
//
// Ensures:
//   - Uses port 6379 when no custom port is provided.
//   - Uses the specified port when --port is provided.
//   - Returns std::nullopt if the configuration is invalid.
static std::optional<ServerConfig> parse_arguments(int argc, char** argv);

// Parses a TCP port and returns std::nullopt if the value is invalid.
//
// Parameters:
//   - value: The string representation of the port.
//
// Ensures:
//   - Returns a port in the range [1, 65535] on success.
//   - Rejects partially parsed or out-of-range values.
//   - Returns std::nullopt on failure.
static std::optional<std::uint16_t> parse_port(const std::string& value);

// Parses a master endpoint from a "host port" argument.
//
// Parameters:
//   - value: A string in the format "<MASTER_HOST> <MASTER_PORT>".
//
// Ensures:
//   - Returns a MasterEndpoint containing the hostname and validated port
//     on success.
//   - Returns std::nullopt if the input format or port is invalid.
//   - Does not establish a network connection.
static std::optional<MasterEndpoint> parse_master_endpoint(
    const std::string& value);

// Processes requests from a connected client_socket.
void handle_connection(
    std::shared_ptr<miniredis::Socket> connection_socket,
    std::shared_ptr<miniredis::Store> store,
    std::shared_ptr<miniredis::ReplicationState> replication_state,
    const ServerConfig& server_config,
    std::shared_ptr<miniredis::ReplicationManager> replication_manager);

// Initializes the TCP server and accepts incoming connections.
int main(int argc, char** argv) {
  const auto server_config = parse_arguments(argc, argv);  // MASTER or REPLICA

  if (!server_config.has_value()) {
    std::cerr << "Invalid server configuration\n";
    return EXIT_FAILURE;
  }

  // Create the listening socket.
  miniredis::Socket listen_socket;

  if (!listen_socket.is_valid()) {
    std::perror("socket");
    return EXIT_FAILURE;
  }

  // Configure address reuse.
  if (!listen_socket.enable_reuse_address()) {
    std::perror("setsockopt");
    return EXIT_FAILURE;
  }

  // Bind the socket to the configured port.
  if (!listen_socket.bind(server_config->listen_port)) {
    std::perror("bind");
    return EXIT_FAILURE;
  }

  // Start listening for incoming connections.
  if (!listen_socket.listen(kBacklog)) {
    std::perror("listen");
    return EXIT_FAILURE;
  }

  std::fprintf(stderr, "Listening on port %d\n",
               static_cast<int>(server_config->listen_port));

  // Create a shared database for all clients.
  auto store = std::make_shared<miniredis::Store>();

  // Create ...
  auto replication_state = std::make_shared<miniredis::ReplicationState>();

  auto replication_manager = std::make_shared<miniredis::ReplicationManager>();

  // Initialize replication handshake.
  if (server_config->role == ServerRole::REPLICA) {
    if (!server_config->upstream_master.has_value()) {
      return EXIT_FAILURE;
    }

    // Own the outgoing connection to the master, no Socket object is created.
    std::optional<miniredis::Socket> upstream;

    // Construct the Socket in-place without copying or moving.
    upstream.emplace();

    // Check whether the underlying socket was created successfully.
    if (!upstream->is_valid()) {
      std::perror("upstream socket");
      return EXIT_FAILURE;
    }

    if (!initiate_handshake(*upstream,
                            {server_config->listen_port, ServerRole::MASTER,
                             server_config->upstream_master})) {
      std::cerr << "Replication handshake failed\n";
      return EXIT_FAILURE;
    }
  }

  // Continuously accept incoming client connections.
  while (true) {
    miniredis::Socket connection_socket = listen_socket.accept();

    if (!connection_socket.is_valid()) {
      if (errno == EINTR) {
        continue;
      }

      std::perror("accept");
      return EXIT_FAILURE;
    }

    // Start a local worker thread to handle the accepted connection.
    // The remote peer may be a regular client or a replica.s
    std::thread connection_worker(
        handle_connection,
        std::make_shared<miniredis::Socket>(std::move(connection_socket)),
        store, replication_state, std::cref(*server_config),
        replication_manager);

    // Allow the worker to execute independently.
    connection_worker.detach();
  }
}

static std::optional<ServerConfig> parse_arguments(int argc, char** argv) {
  ServerConfig server_config;

  for (int i = 1; i < argc; ++i) {
    std::string_view arg = argv[i];

    if (arg == "--port") {
      // Ensure the flag is followed by a value.
      if (i + 1 >= argc) {
        return std::nullopt;
      }

      const std::string port_str = argv[++i];

      std::optional<std::uint16_t> port = parse_port(port_str);

      if (!port.has_value()) {
        return std::nullopt;
      }

      server_config.listen_port = *port;
    } else if (arg == "--replicaof") {
      if (i + 1 >= argc) {
        return std::nullopt;
      }

      server_config.upstream_master = parse_master_endpoint(argv[++i]);

      if (!server_config.upstream_master.has_value()) {
        return std::nullopt;
      }

      server_config.role = ServerRole::REPLICA;
    } else if (arg == "--dir") {
      if (i + 1 >= argc) {
        return std::nullopt;
      }

      server_config.dir = argv[++i];
    } else if (arg == "--dbfilename") {
      if (i + 1 >= argc) {
        return std::nullopt;
      }

      server_config.dbfilename = argv[++i];
    }
  }

  return server_config;
}

static std::optional<std::uint16_t> parse_port(const std::string& port_str) {
  int port = 0;

  const auto [ptr, ec] =
      std::from_chars(port_str.data(), port_str.data() + port_str.size(), port);

  if (ec != std::errc{} || ptr != port_str.data() + port_str.size() ||
      port <= 0 || port > 65535) {
    return std::nullopt;
  }

  return static_cast<std::uint16_t>(port);
}

static std::optional<MasterEndpoint> parse_master_endpoint(
    const std::string& value) {
  const auto pos = value.find(' ');

  if (pos == std::string::npos) {
    return std::nullopt;
  }

  std::string host = value.substr(0, pos);
  std::string port_str = value.substr(pos + 1);

  if (host.empty()) {
    return std::nullopt;
  }

  const auto port = parse_port(port_str);

  if (!port.has_value()) {
    return std::nullopt;
  }

  return MasterEndpoint{host, *port};
}

void handle_connection(
    std::shared_ptr<miniredis::Socket> connection_socket,
    std::shared_ptr<miniredis::Store> store,
    std::shared_ptr<miniredis::ReplicationState> replication_state,
    const ServerConfig& server_config,
    std::shared_ptr<miniredis::ReplicationManager> replication_manager) {
  char buffer[kBufferSize];

  miniredis::TransactionContext transaction;

  bool is_registered_replica = false;

  while (true) {
    const ssize_t bytes_received =
        connection_socket->receive(buffer, sizeof(buffer));

    if (bytes_received == 0) {
      break;
    }

    if (bytes_received == -1) {
      if (errno == EINTR) {
        continue;
      }

      std::perror("recv");
      break;
    }

    // Parse the incoming RESP request.
    const std::string request(buffer, bytes_received);

    const std::vector<std::string> args =
        miniredis::resp::parse_request(request);

    // Execute the command and obtain its result.
    const miniredis::CommandResult result = miniredis::execute_command(
        args, *store, transaction, server_config, *replication_state);

    if (server_config.role == ServerRole::MASTER && result.should_propagate) {
      replication_manager->propagate(miniredis::resp::encode_array(args));
    }

    // Send the response before performing connection actions.
    if (!connection_socket->send_all(result.response)) {
      std::fprintf(stderr, "Failed to send response.\n");
      break;
    }

    switch (result.action) {
      case miniredis::ConnectionAction::NONE:
        break;

      case miniredis::ConnectionAction::REGISTER_REPLICA:
        if (!is_registered_replica) {
          replication_manager->register_replica(connection_socket);
          is_registered_replica = true;
        }
        break;
    }
  }

  // Release the manager's ownership when the replica disconnects.
  if (is_registered_replica) {
    replication_manager->unregister_replica(connection_socket);
  }
}
