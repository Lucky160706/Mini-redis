#include "connection.hpp"

#include <cerrno>
#include <cstddef>
#include <cstdio>
#include <iostream>
#include <string>
#include <vector>

#include "../commands/command.hpp"
#include "../protocol/resp.hpp"
#include "../pubsub/pubsub.hpp"

namespace miniredis {

void handle_connection(
    const std::shared_ptr<Socket>& connection_socket,
    const std::shared_ptr<Store>& store,
    const std::shared_ptr<ReplicationState>& replication_state,
    const ServerConfig& server_config,
    const std::shared_ptr<ReplicationManager>& replication_manager,
    const std::shared_ptr<PubSubManager>& pubsub_manager,
    const ClientId client_id) {
  char buffer[kBufferSize];

  TransactionContext transaction;
  SubscriptionContext subscription{.client_id = client_id, .channels = {}};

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

    const std::vector<std::string> args = resp::parse_request(request);

    // Execute the command and obtain its result.
    const CommandResult result =
        execute_command(args, *store, transaction, server_config,
                        *replication_state, replication_manager.get(),
                        &subscription, pubsub_manager.get(), connection_socket);

    // Persist modifying commands before acknowledging the client.
    if (result.should_propagate) {
      if (!append_aof_command(server_config, args)) {
        connection_socket->send_all("-ERR AOF persistence failed\r\n");
        continue;
      }
    }

    // Propagate modifying commands to replicas.
    if (server_config.role == ServerRole::MASTER && result.should_propagate) {
      replication_manager->propagate(resp::encode_array(args),
                                     *replication_state);
    }

    // Send the response before performing connection actions.
    if (!connection_socket->send_all(result.response)) {
      std::fprintf(stderr, "Failed to send response.\n");
      break;
    }

    switch (result.action) {
      case ConnectionAction::NONE:
        break;

      case ConnectionAction::REGISTER_REPLICA:
        if (!is_registered_replica) {
          replication_manager->register_replica(connection_socket);
          is_registered_replica = true;
        }
        break;

      case ConnectionAction::ACKNOWLEDGE_REPLICA:
        if (is_registered_replica) {
          replication_manager->acknowledge(connection_socket,
                                           result.ack_offset);
        }
        break;
    }
  }

  // Removes all subscriptions associated with the disconnected client.
  pubsub_manager->remove_client(subscription);

  // Release the manager's ownership when the replica disconnects.
  if (is_registered_replica) {
    replication_manager->unregister_replica(connection_socket);
  }
}

void handle_replication(Socket upstream_socket, std::shared_ptr<Store> store,
                        std::shared_ptr<ReplicationState> replication_state,
                        const ServerConfig& server_config) {
  char buffer[kBufferSize];

  std::string receive_buffer;
  receive_buffer.reserve(kBufferSize);

  TransactionContext transaction;

  // Receive bytes from the TCP connection
  while (true) {
    const ssize_t bytes_received =
        upstream_socket.receive(buffer, sizeof(buffer));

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

    // 2. Append new bytes to the persistent receive buffer.
    receive_buffer.append(buffer, static_cast<std::size_t>(bytes_received));

    std::size_t consumed = 0;

    // Process all complete commands in the receive buffer.
    while (consumed < receive_buffer.size()) {
      const std::string_view input =
          std::string_view(receive_buffer).substr(consumed);

      const auto parsed_result = resp::parse_next_request(input);

      // Preserve incomplete commands for the next receive().
      if (parsed_result.status == resp::ParseStatus::INCOMPLETE) {
        break;
      }

      // Terminate the replication connection on malformed input.
      if (parsed_result.status == resp::ParseStatus::INVALID) {
        std::cerr << "Invalid replication command\n";
        return;
      }

      // Execute the propagated command without sending a response.
      const CommandResult command_result =
          execute_command(parsed_result.args, *store, transaction,
                          server_config, *replication_state);

      if (command_result.should_reply_to_master) {
        upstream_socket.send_all(command_result.response);
      }

      replication_state->offset.fetch_add(parsed_result.bytes_consumed);

      // Advance to the next unprocessed command.
      consumed += parsed_result.bytes_consumed;
    }

    // Removed all processed bytes
    if (consumed > 0) {
      receive_buffer.erase(0, consumed);
    }
  }
}

}  // namespace miniredis
