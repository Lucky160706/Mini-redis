#include "replication.hpp"

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace miniredis {

static bool send_handshake_command(Socket& upstream,
                                   const std::vector<std::string>& args,
                                   std::string_view expected_response);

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

bool initiate_handshake(Socket& upstream, const ServerConfig& server_config) {
  if (!server_config.upstream_master.has_value() ||
      !upstream.connect(server_config.upstream_master->host,
                        server_config.upstream_master->port)) {
    return false;
  }

  return send_handshake_command(upstream, {"PING"}, "+PONG\r\n") &&
         send_handshake_command(upstream,
                                {"REPLCONF", "listening-port",
                                 std::to_string(server_config.listen_port)},
                                "+OK\r\n") &&
         send_handshake_command(upstream, {"REPLCONF", "capa", "psync2"},
                                "+OK\r\n") &&
         upstream.send_all(resp::encode_array({"PSYNC", "?", "-1"}));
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

}  // namespace miniredis