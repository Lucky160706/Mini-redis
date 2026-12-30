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

// Executes a command and generates a RESP-encoded response.
//
// Parameters:
//   - args: The command name followed by its arguments.
//   - store: The shared key-value storage.
//
// Requires:
//   - Nothing.
//
// Modifies:
//   - May inser or update key-value pairs
//
// Ensures:
//   - PING: Returns a RESP Simple String containing "PONG".
//   - ECHO: Returns the provided message as a RESP Bulk String.
//   - SET: Inserts or overwrites the key-value pair and returns
//     a RESP Simple String containing "OK".
//   - GET: Returns the stored value as a RESP Bulk String,
//     or a RESP Null Bulk String if the key does not exist.
//   - Returns a RESP error for invalid or unknown commands.
CommandResult execute_command(const std::vector<std::string>& args,
                              Store& store, TransactionContext& transaction,
                              const ServerConfig& config,
                              ReplicationState& replication,
                              ReplicationManager* replication_manager = nullptr,
                              SubscriptionContext* subscription = nullptr);

// Returns whether the command belongs to the supported write commands.
bool is_write_command(std::string_view command);

}  // namespace miniredis

#endif  // COMMAND_HPP