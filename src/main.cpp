#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "network/socket.hpp"

// Initializes the TCP server and accepts incoming connections.
//
// Parameters:
//   - None.
//
// Requires:
//   - The configured port is available.
//
// Modifies:
//   - Creates and configures a listening socket.
//   - Accepts and closes incoming client connections.
//
// Ensures:
//   - Listens on port 6379 after successful initialization.
//   - Returns a non-zero exit status on initialization failure
//     or an unrecoverable accept error.
int main() {
  constexpr std::uint16_t kPort = 6379;
  constexpr int kBacklog = 16;
  constexpr char kPong[] = "+PONG\r\n";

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

  // Send the PONG response
  if (!client.send_all(kPong)) {
    std::fprintf(stderr, "Failed to send PONG response.\n");
    return EXIT_FAILURE;
  }

  return EXIT_SUCCESS;
}