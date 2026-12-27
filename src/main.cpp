
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "commands/command.hpp"
#include "network/socket.hpp"
#include "protocol/resp.hpp"
#include "storage/store.hpp"

constexpr std::uint16_t kPort = 6379;
constexpr int kBacklog = 16;
constexpr std::size_t kBufferSize = 1024;

// Processes requests from a connected client.
void handle_client(miniredis::Socket client,
                   std::shared_ptr<miniredis::Store> store);

// Initializes the TCP server and accepts incoming connections.
int main() {
  // Create the listening socket.
  miniredis::Socket server;

  if (!server.is_valid()) {
    std::perror("socket");
    return EXIT_FAILURE;
  }

  // Configure address reuse.
  if (!server.enable_reuse_address()) {
    std::perror("setsockopt");
    return EXIT_FAILURE;
  }

  // Bind the socket to the configured port.
  if (!server.bind(kPort)) {
    std::perror("bind");
    return EXIT_FAILURE;
  }

  // Start listening for incoming connections.
  if (!server.listen(kBacklog)) {
    std::perror("listen");
    return EXIT_FAILURE;
  }

  std::fprintf(stderr, "Listening on port %d\n", static_cast<int>(kPort));

  // Create a shared database for all clients.
  auto store = std::make_shared<miniredis::Store>();

  // Continuously accept incoming client connections.
  while (true) {
    miniredis::Socket client = server.accept();

    if (!client.is_valid()) {
      if (errno == EINTR) {
        continue;
      }

      std::perror("accept");
      return EXIT_FAILURE;
    }

    // Transfer socket ownership to a worker thread.
    std::thread worker(handle_client, std::move(client), store);

    // Allow the worker to execute independently.
    worker.detach();
  }
}

void handle_client(miniredis::Socket client,
                   std::shared_ptr<miniredis::Store> store) {
  char buffer[kBufferSize];

  miniredis::TransactionContext transaction;

  while (true) {
    const ssize_t bytes_received = client.receive(buffer, sizeof(buffer));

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

    const std::string request(buffer, bytes_received);

    const std::vector<std::string> args =
        miniredis::resp::parse_request(request);

    const std::string response =
        miniredis::execute_command(args, *store, transaction);

    if (!client.send_all(response)) {
      std::fprintf(stderr, "Failed to send PONG response.\n");
      break;
    }
  }
}