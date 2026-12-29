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

  replicas_.emplace_back(std::make_shared<ReplicaConnection>(
      ReplicaConnection{std::move(replica), 0}));
}

void ReplicationManager::unregister_replica(
    const std::shared_ptr<Socket>& replica) {
  std::lock_guard lk(mutex_);

  const auto it =
      std::find_if(replicas_.begin(), replicas_.end(),
                   [&replica](const std::shared_ptr<ReplicaConnection>& u) {
                     return u && u->socket == replica;
                   });

  if (it == replicas_.end()) {
    return;
  }

  // Swap the target replica with the last element.
  std::swap(*it, replicas_.back());

  // Remove the target and release the manager's ownership.
  replicas_.pop_back();
}

void ReplicationManager::propagate(const std::string& request,
                                   ReplicationState& replication,
                                   bool is_write) {
  std::lock_guard lk(mutex_);

  replication.offset += request.size();

  if (is_write) {
    last_write_offset_ = replication.offset.load(std::memory_order_relaxed);
  }

  for (std::size_t i = 0; i < replicas_.size();) {
    auto& replica = replicas_[i];

    if (replica && replica->socket && replica->socket->send_all(request)) {
      ++i;
    } else {
      // Remove the invalid or failed replica using swap-and-pop.
      std::swap(replica, replicas_.back());
      replicas_.pop_back();

      // Recheck the replica moved into the current position.
    }
  }
}

std::size_t ReplicationManager::replica_count() const {
  std::lock_guard lk(mutex_);

  return replicas_.size();
}

void ReplicationManager::acknowledge(const std::shared_ptr<Socket>& replica,
                                     std::uint64_t offset) {
  std::lock_guard lk(mutex_);

  const auto it =
      std::find_if(replicas_.begin(), replicas_.end(),
                   [&replica](const std::shared_ptr<ReplicaConnection>& u) {
                     return u && u->socket == replica;
                   });
  if (it == replicas_.end()) {
    return;
  }

  // Only notify waiting threads when acknowledgement progress increases.
  if (offset > (*it)->ack_offset) {
    (*it)->ack_offset = offset;
    cv_.notify_all();
  }
}

std::size_t ReplicationManager::count_acknowledged(
    std::uint64_t target_offset) const {
  std::lock_guard lk(mutex_);

  return count_acknowledged_locked(target_offset);
}

void ReplicationManager::request_acknowledgements(
    ReplicationState& replication) {
  const std::string request = resp::encode_array({"REPLCONF", "GETACK", "*"});

  propagate(request, replication, false);
}

std::size_t ReplicationManager::wait_for_acknowledgements(
    std::size_t required_replicas, std::chrono::milliseconds timeout,
    ReplicationState& replication) {
  std::unique_lock lk(mutex_);

  const std::uint64_t target_offset = last_write_offset_;

  std::size_t acknowledged = count_acknowledged_locked(target_offset);

  if (acknowledged >= required_replicas) {
    return acknowledged;
  }

  // Request replica acknowledgements before waiting.
  const bool has_replicas = !replicas_.empty();

  // Release the mutex to avoid recursive locking.
  lk.unlock();

  if (has_replicas) {
    request_acknowledgements(replication);
  }

  lk.lock();

  // Recounts acknowledgements whenever the predicate is evaluated.
  const auto predicate = [&] {
    acknowledged = count_acknowledged_locked(target_offset);
    return acknowledged >= required_replicas;
  };

  if (timeout == std::chrono::milliseconds::zero()) {
    cv_.wait(lk, predicate);
  } else {
    cv_.wait_for(lk, timeout, predicate);
  }

  return acknowledged;
}

std::size_t ReplicationManager::count_acknowledged_locked(
    std::uint64_t target_offset) const {
  return count_if(
      replicas_.begin(), replicas_.end(),
      [&target_offset](const std::shared_ptr<ReplicaConnection>& u) {
        return u && u->ack_offset >= target_offset;
      });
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