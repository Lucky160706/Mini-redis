#include "socket.hpp"

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <string>

namespace miniredis {

Socket::Socket() : fd_(::socket(AF_INET, SOCK_STREAM, 0)) {}

Socket::Socket(int fd) : fd_(fd) {}

Socket::~Socket() {
  if (is_valid()) {
    ::close(fd_);
  }
}

Socket::Socket(Socket&& other) noexcept : fd_(other.fd_) { other.fd_ = -1; }

int Socket::fd() const { return fd_; }

bool Socket::is_valid() const { return fd_ >= 0; }

bool Socket::enable_reuse_address() {
  const int enabled = 1;

  return ::setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, &enabled,
                      sizeof(enabled)) == 0;
}

bool Socket::bind(std::uint16_t port) {
  sockaddr_in addr{};

  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_ANY);
  addr.sin_port = htons(port);

  return ::bind(fd_, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) ==
         0;
}

bool Socket::listen(int backlog) { return ::listen(fd_, backlog) == 0; }

Socket Socket::accept() const {
  int client_fd = ::accept(fd_, nullptr, nullptr);
  return Socket(client_fd);
}

bool Socket::send_all(const std::string& data) const {
  size_t total_sent = 0;

  while (total_sent < data.size()) {
    ssize_t bytes_sent =
        ::send(fd_, data.data() + total_sent, data.size() - total_sent, 0);

    if (bytes_sent <= 0) {
      return false;
    }
    total_sent += static_cast<size_t>(bytes_sent);
  }
  return true;
}

ssize_t Socket::receive(char* buffer, std::size_t capacity) const {
  return ::recv(fd_, buffer, capacity, 0);
}

bool Socket::connect(const std::string& host, std::uint16_t port) {
  struct addrinfo hints{};

  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;

  struct addrinfo* result = nullptr;

  const std::string port_str = std::to_string(port);

  // Resolve the remote hostname and port
  int status = getaddrinfo(host.c_str(), port_str.c_str(), &hints, &result);

  if (status != 0) {
    return false;
  }

  // Establish the TCP connection.
  const bool connected =
      ::connect(fd(), result->ai_addr, result->ai_addrlen) == 0;

  // Release the resolved address information.
  ::freeaddrinfo(result);

  return connected;
}

std::optional<std::string> Socket::receive_line() {
  std::string response;
  char byte;

  while (true) {
    ssize_t bytes_received = ::recv(fd(), &byte, sizeof(char), 0);

    if (bytes_received > 0) {
      response.push_back(byte);

      if (response.ends_with("\r\n")) {
        return response;
      }

    } else {
      return std::nullopt;
    }
  }
}

}  // namespace miniredis