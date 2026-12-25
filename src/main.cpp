#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "network/socket.hpp"

constexpr std::uint16_t kPort = 6379;
constexpr int kBacklog = 16;
constexpr char kPong[] = "+PONG\r\n";
constexpr std::size_t kBufferSize = 1024;

// Processes requests from a connected client.
void handle_client(const miniredis::Socket& client);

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

  // Accept a client connection.
  miniredis::Socket client = server.accept();

  if (!client.is_valid()) {
    std::perror("accept");
    return EXIT_FAILURE;
  }

  // Process requests until the client disconnects.
  handle_client(client);

  return EXIT_SUCCESS;
}

void handle_client(const miniredis::Socket& client) {
  char buffer[kBufferSize];

  while (true) {
    ssize_t bytes_received = client.receive(buffer, sizeof(buffer));

    if (bytes_received == 0) {
      break;
    }

    if (bytes_received == -1) {
      std::perror("recv");
      break;
    }

    if (!client.send_all(kPong)) {
      std::fprintf(stderr, "Failed to send PONG response.\n");
      break;
    }
  }
}