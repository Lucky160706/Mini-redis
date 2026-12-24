#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

// Handles requests from a connected client and closes its socket
// when the client disconnects or communication fails.
void handle_client(int client_fd);

// Executes a parse Redis command and returns its RESP response.
std::string execute_command(const std::vector<std::string>& args);

// Parses a complete RESP array of bulk strings into command arguments.
std::vector<std::string> parse_request(const std::string& request);

// Encodes a string as a RESP bulk string.
std::string encode_bulk_string(const std::string& value);

int main(int argc, char** argv) {
  // Flush after every std::cout / std::cerr
  std::cout << std::unitbuf;
  std::cerr << std::unitbuf;

  int server_fd = socket(AF_INET, SOCK_STREAM, 0);
  if (server_fd < 0) {
    std::cerr << "Failed to create server socket\n";
    return 1;
  }

  // Since the tester restarts your program quite often, setting SO_REUSEADDR
  // ensures that we don't run into 'Address already in use' errors
  int reuse = 1;
  if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) <
      0) {
    std::cerr << "setsockopt failed\n";
    return 1;
  }

  struct sockaddr_in server_addr;
  server_addr.sin_family = AF_INET;
  server_addr.sin_addr.s_addr = INADDR_ANY;
  server_addr.sin_port = htons(6379);

  if (bind(server_fd, (struct sockaddr*)&server_addr, sizeof(server_addr)) !=
      0) {
    std::cerr << "Failed to bind to port 6379\n";
    return 1;
  }

  int connection_backlog = 5;
  if (listen(server_fd, connection_backlog) != 0) {
    std::cerr << "listen failed\n";
    return 1;
  }

  struct sockaddr_in client_addr;
  socklen_t client_addr_len = sizeof(client_addr);
  std::cout << "Waiting for a client to connect...\n";

  // You can use print statements as follows for debugging, they'll be visible
  // when running tests.
  std::cout << "Logs from your program will appear here!\n";

  while (true) {
    int client_fd =
        accept(server_fd, (struct sockaddr*)&client_addr, &client_addr_len);

    if (client_fd == -1) {
      std::cerr << "Failed to accept client connection.\n";

      close(server_fd);
      return 1;
    }

    std::cout << "Client connected\n";

    std::thread worker(handle_client, client_fd);

    worker.detach();
  }
}

void handle_client(int client_fd) {
  char buffer[1024];

  while (true) {
    ssize_t bytes_received = recv(client_fd, buffer, sizeof(buffer), 0);

    if (bytes_received == -1) {
      std::cerr << "Failed to receive data from client.\n";
      break;
    }

    if (bytes_received == 0) {
      break;
    }

    std::string request(buffer, bytes_received);

    std::vector<std::string> args = parse_request(request);

    std::string response = execute_command(args);

    ssize_t bytes_sent = send(client_fd, response.data(), response.size(), 0);

    if (bytes_sent == -1) {
      std::cerr << "Failed to send response to client.\n";

      break;
    }
  }
  close(client_fd);
}

std::string execute_command(const std::vector<std::string>& args) {
  const std::string& command = args[0];

  if (command == "PING") {
    return "+PONG\r\n";
  } else if (command == "ECHO") {
    return encode_bulk_string(args[1]);
  }
  return "-ERR unknown command\r\n";
}

std::vector<std::string> parse_request(const std::string& request) {
  std::vector<std::string> args;

  size_t pos = 0;

  size_t line_end = request.find("\r\n", pos);

  // Parse the array header.
  int num_elements = stoi(request.substr(1, line_end - 1));

  // Move to the first bulk string header.
  pos = line_end + 2;

  for (int i = 0; i < num_elements; ++i) {
    // Parse the bulk string header.
    line_end = request.find("\r\n", pos);
    int length = stoi(request.substr(pos + 1, line_end - pos - 1));

    // Extract the payload.
    std::string value = request.substr(line_end + 2, length);

    // Append the payload to args.
    args.push_back(value);

    // Move pos to the next bulk string.
    pos = line_end + length + 4;
  }

  return args;
}

std::string encode_bulk_string(const std::string& value) {
  std::string payload = "$" + std::to_string(value.size());
  payload += "\r\n" + value + "\r\n";
  return payload;
}
