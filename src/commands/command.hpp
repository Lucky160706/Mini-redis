#ifndef COMMAND_HPP
#define COMMAND_HPP

#include <cctype>
#include <chrono>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "../config/config.hpp"
#include "../persistence/rdb.hpp"
#include "../protocol/resp.hpp"
#include "../replication/replication.hpp"
#include "../storage/store.hpp"

namespace miniredis {
// Maintains transaction state for an individual client connection.
struct TransactionContext {
  bool active = false;

  std::vector<std::vector<std::string>> queued_commands;

  std::unordered_map<std::string, std::uint64_t> watched_keys;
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
std::string execute_command(const std::vector<std::string>& args, Store& store,
                            TransactionContext& transaction,
                            const ServerConfig& config,
                            ReplicationState& replication);

}  // namespace miniredis

#endif  // COMMAND_HPP