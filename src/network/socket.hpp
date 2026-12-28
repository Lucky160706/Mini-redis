#ifndef SOCKET_HPP
#define SOCKET_HPP

#include <cstdint>
#include <optional>
#include <string>

namespace miniredis {

constexpr int kBacklog = 16;
constexpr std::size_t kBufferSize = 1024;

// Represents an IPv4 TCP socket with exclusive ownership of its
// underlying file descriptor.
//
// The socket automatically releases its descriptor when destroyed.
// Copying is disabled to prevent multiple ownership.
//
// Invariants:
//   - fd_ >= 0 if the object owns a valid socket descriptor.
//   - fd_ == -1 if socket creation failed.
class Socket {
 public:
  // Creates an IPv4 TCP socket.
  Socket();

  // Takes ownership of an existing socket descriptor.
  explicit Socket(int fd);

  // Releases the owned socket descriptor if valid.
  ~Socket();

  // Prevents copy construction to preserve exclusive ownership.
  Socket(const Socket&) = delete;

  // Transfer socket ownership from another object.
  Socket(Socket&& socket) noexcept;

  // Prevents copy assignment to preserve exclusive ownership.
  Socket& operator=(const Socket&) = delete;

  // Returns the underlying socket descriptor.
  int fd() const;

  // Checks whether the socket owns a valid descriptor.
  bool is_valid() const;

  // Enables address reuse before binding the socket.
  bool enable_reuse_address();

  // Binds the socket to a local IPv4 port.
  bool bind(std::uint16_t port);

  // Starts listening for incoming client connections.
  bool listen(int backlog);

  // Accepts an incoming client connection.
  Socket accept() const;

  // Sends the entire message through a connected TCP socket.
  //
  // Requires:
  //   - The socket is valid and connected.
  //
  // Ensures:
  //   - Returns true if all bytes are accepted by the socket.
  //   - Returns false if transmission cannot be completed.
  //   - Does not transfer socket ownership.
  bool send_all(const std::string& data) const;

  // Receives byte from the connected client.
  ssize_t receive(char* buffer, std::size_t capacity) const;

  // Connects the socket to a remote TCP endpoint.
  //
  // Parameters:
  //   - host: The remote hostname or IPv4 address.
  //   - port: The remote port in host byte order.
  //
  // Requires:
  //   - The socket is valid and not already connected.
  //
  // Ensures:
  //   - Returns true if the connection succeeds.
  //   - Returns false if resolution or connection fails.
  //   - Does not transfer ownership of the socket.
  bool connect(const std::string& host, std::uint16_t port);

  // Receives one CRLF-terminated line from a connected TCP socket.
  //
  // Requires:
  //   - The socket is valid and connected.
  //
  // Ensures:
  //   - Returns the complete line, including CRLF, on success.
  //   - Returns std::nullopt if the connection closes or receiving fails.
  //   - Does not consume bytes belonging to the next response.
  std::optional<std::string> receive_line();

 private:
  int fd_;  // Owned socket descriptor, or -1 if invalid.
};

}  // namespace miniredis

#endif  // SOCKET_HPP