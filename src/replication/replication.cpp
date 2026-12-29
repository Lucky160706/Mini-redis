#include "replication.hpp"

// #include <algorithm>
// #include <cstdint>
// #include <string>
// #include <utility>
// #include <vector>

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <initializer_list>
#include <sstream>
#include <string>

namespace miniredis {

static bool send_handshake_command(Socket& upstream,
                                   const std::vector<std::string>& args,
                                   std::string_view expected_response);

// Validates the FULLRESYNC response and consumes the RDB snapshot.
static bool receive_fullresync(Socket& upstream);

void ReplicationManager::register_replica(std::shared_ptr<Socket> replica) {
  std::lock_guard lk(mutex_);

  replica_sockets_.push_back(std::move(replica));
}

void ReplicationManager::unregister_replica(
    const std::shared_ptr<Socket>& replica) {
  std::lock_guard lk(mutex_);

  const auto it =
      std::find(replica_sockets_.begin(), replica_sockets_.end(), replica);

  if (it == replica_sockets_.end()) {
    return;
  }

  // Swap the target replica with the last element.
  std::swap(*it, replica_sockets_.back());

  // Remove the target and release the manager's ownership.
  replica_sockets_.pop_back();
}

void ReplicationManager::propagate(const std::string& request) {
  std::lock_guard lk(mutex_);

  for (std::size_t i = 0; i < replica_sockets_.size();) {
    auto& replica = replica_sockets_[i];

    if (replica && replica->send_all(request)) {
      ++i;
    } else {
      // Remove the invalid or failed replica using swap-and-pop.
      std::swap(replica, replica_sockets_.back());
      replica_sockets_.pop_back();

      // Recheck the replica moved into the current position.
    }
  }
}

std::size_t ReplicationManager::replica_count() const {
  std::lock_guard lk(mutex_);

  return replica_sockets_.size();
}

bool initiate_handshake(Socket& upstream, const ServerConfig& server_config) {
  if (!server_config.upstream_master.has_value() ||
      !upstream.connect(server_config.upstream_master->host,
                        server_config.upstream_master->port)) {
    return false;
  }

  const ReplicationState replication;

  const std::string expected_response =
      resp::encode_simple_string("FULLRESYNC " + replication.replication_id +
                                 " 0") +
      resp::encode_rdb_transfer(rdb::empty_snapshot());

  return send_handshake_command(upstream, {"PING"}, "+PONG\r\n") &&
         send_handshake_command(upstream,
                                {"REPLCONF", "listening-port",
                                 std::to_string(server_config.listen_port)},
                                "+OK\r\n") &&
         send_handshake_command(upstream, {"REPLCONF", "capa", "psync2"},
                                "+OK\r\n") &&
         upstream.send_all(resp::encode_array({"PSYNC", "?", "-1"})) &&
         receive_fullresync(upstream);
}

static bool send_handshake_command(Socket& upstream,
                                   const std::vector<std::string>& args,
                                   std::string_view expected_response) {
  std::string request = resp::encode_array(args);

  if (!upstream.send_all(request)) {
    return false;
  }

  std::optional<std::string> response = upstream.receive_line();

  return response.has_value() && *response == expected_response;
}

static bool receive_fullresync(Socket& upstream) {
  // Store the FULLRESYNC response
  std::string response;

  // Stores the RDB length header.
  std::string rdb_header;

  // Receive FULLRESYNC and RDB header + Read two CRLF-terminated lines
  for (auto* line : {&response, &rdb_header}) {
    // Temporary storage for one received bytes
    char byte;

    // Read until the end of current line
    while (!line->ends_with("\r\n")) {
      if (upstream.receive(&byte, 1) <= 0) {
        return false;
      }

      // Append the received byte to the current line.
      line->push_back(byte);
    }

    // Remove the trailing CRLF characters
    line->resize(line->size() - 2);
  }

  // Validate FULLRESYNC metadata.

  // Create a stream for parsing the response.
  std::istringstream stream(response);

  // Store individual response fields.
  std::string status;
  std::string replication_id;
  std::uint64_t offset = 0;

  // Extract and validate the FULLRESYNC fields.
  if (!(stream >> status >> replication_id >> offset) ||
      status != "+FULLRESYNC") {
    return false;
  }

  // Parse RDB payload length.

  // Ensure the RDB header starts with '$'.
  if (rdb_header.empty() || rdb_header.front() != '$') {
    return false;
  }

  // Number of RDB bytes remaining to be consumed.
  std::size_t remaining = 0;

  // Convert the RDB length into an integer.
  const auto [ptr, ec] = std::from_chars(
      rdb_header.data() + 1, rdb_header.data() + rdb_header.size(), remaining);

  // Ensure the entire length was parsed successfully.
  if (ec != std::errc{} || ptr != rdb_header.data() + rdb_header.size()) {
    return false;
  }

  // Consume exactly the RDB payload.

  // Temporary buffer for receiving binary RDB data.
  char buffer[1024];

  // Continue until all RDB bytes have been consumed.
  while (remaining > 0) {
    // Read no more than the remaining RDB bytes.
    const auto n =
        upstream.receive(buffer, std::min(remaining, sizeof(buffer)));

    // Detect connection closure or receive failure.
    if (n <= 0) {
      return false;
    }

    // Update the number of unread RDB bytes.
    remaining -= static_cast<std::size_t>(n);
  }

  // FULLRESYNC and RDB payload have been consumed successfully.
  return true;
}

}  // namespace miniredis