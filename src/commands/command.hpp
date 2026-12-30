#ifndef COMMAND_HPP
#define COMMAND_HPP

#include <cctype>
#include <chrono>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "../config/config.hpp"
#include "../persistence/rdb.hpp"
#include "../protocol/resp.hpp"
#include "../pubsub/pubsub.hpp"
#include "../replication/replication.hpp"
#include "../storage/store.hpp"

namespace miniredis {

// Maintains transaction state for an individual client connection.
struct TransactionContext {
  bool active = false;

  std::vector<std::vector<std::string>> queued_commands;

  std::unordered_map<std::string, std::uint64_t> watched_keys;
};

// Represents an action required after sending a command response.
enum class ConnectionAction { NONE, REGISTER_REPLICA, ACKNOWLEDGE_REPLICA };

// Represents a command response and its required connection action.
struct CommandResult {
  std::string response;

  ConnectionAction action = ConnectionAction::NONE;

  bool should_propagate = false;

  bool should_reply_to_master = false;

  std::uint64_t ack_offset = 0;
};

// Executes a parsed command using the current connection state.
//
// Parameters:
//   - args: Parsed command arguments.
//   - store: Shared database storage.
//   - transaction: Connection-local transaction state.
//   - config: Current server configuration.
//   - replication: Server replication state.
//   - replication_manager: Optional shared replication registry.
//   - subscription: Optional connection-local subscription state.
//   - pubsub_manager: Optional shared subscription registry.
//
// Ensures:
//   - Dispatches the command to the appropriate handler.
//   - Returns the command execution result.
//   - Does not take ownership of the optional managers.
CommandResult execute_command(const std::vector<std::string>& args,
                              Store& store, TransactionContext& transaction,
                              const ServerConfig& config,
                              ReplicationState& replication,
                              ReplicationManager* replication_manager = nullptr,
                              SubscriptionContext* subscription = nullptr,
                              PubSubManager* pubsub_manager = nullptr);

// Returns whether the command belongs to the supported write commands.
bool is_write_command(std::string_view command);

}  // namespace miniredis

#endif  // COMMAND_HPP