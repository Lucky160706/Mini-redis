#include "command.hpp"

namespace miniredis {

// ============================================================
// Command Types
// ============================================================

// Represents the supported Redis command types.
enum class CommandType {
  PING,
  ECHO,
  SET,
  GET,
  RPUSH,
  LPUSH,
  LRANGE,
  LLEN,
  LPOP,
  BLPOP,
  TYPE,
  XADD,
  XRANGE,
  XREAD,
  INCR,
  MULTI,
  EXEC,
  DISCARD,
  WATCH,
  UNWATCH,
  INFO,
  REPLCONF,
  PSYNC,
  CONFIG,
  WAIT,
  KEYS,
  SUBSCRIBE,
  PUBLISH,
  UNSUBSCRIBE,
  ZADD,
  ZRANK,
  ZRANGE,
  ZCARD,
  ZSCORE,
  ZREM,
  UNKNOWN
};

// ============================================================
// Internal Function Declarations
// ============================================================

// Returns an uppercase copy of the given string.
static std::string normalize(std::string_view input);

// Identifies a Redis command from its name.
// Returns CommandType::UNKNOWN if unsupported.
static CommandType parse_command_type(std::string_view command);

// Returns the appropriate PING response for the current client.
//
// Parameters:
//   - subscription: The client's optional subscription context.
//
// Ensures:
//   - Returns a RESP array if the client is in subscribed mode.
//   - Returns a RESP simple string otherwise.
//   - Does not modify the subscription state.
static std::string execute_ping(const std::vector<std::string>& args,
                                SubscriptionContext* subscription);

// Executes ECHO and returns the supplied message.
static std::string execute_echo(const std::vector<std::string>& args);

// Stores a string value with an optional expiration time.
static std::string execute_set(const std::vector<std::string>& args,
                               Store& store);

// Retrieves a stored string or returns a null bulk string.
static std::string execute_get(const std::vector<std::string>& args,
                               Store& store);

// Appends elements to a list and returns its updated length.
static std::string execute_rpush(const std::vector<std::string>& args,
                                 Store& store);

// Prepends elements to a list and returns a RESP integer.
static std::string execute_lpush(const std::vector<std::string>& args,
                                 Store& store);

// Returns the elements within the requested, inclusive list range.
static std::string execute_lrange(const std::vector<std::string>& args,
                                  Store& store);

// Returns the length of a list as a RESP integer.
static std::string execute_llen(const std::vector<std::string>& args,
                                Store& store);

// Executes LPOP with an optional removal count.
static std::string execute_lpop(const std::vector<std::string>& args,
                                Store& store);

// Executes BLPOP and returns the key and removed element.
static std::string execute_blpop(const std::vector<std::string>& args,
                                 Store& store);

// Executes TYPE and returns the stored value type as a RESP simple string.
static std::string execute_type(const std::vector<std::string>& args,
                                Store& store);

// Executes XADD and returns the inserted stream entry ID.
static std::string execute_xadd(const std::vector<std::string>& args,
                                Store& store);

// Executes XRANGE and returns matching entries as a nested RESP array.
static std::string execute_xrange(const std::vector<std::string>& args,
                                  Store& store);

// Executes XREAD for one or more streams and returns matching entries
// grouped by stream key as a RESP array, or a null array if none match.
static std::string execute_xread(const std::vector<std::string>& args,
                                 Store& store);

// Executes INCR and returns the incremented value as a RESP integer,
// or a RESP error if the operation fails.
static std::string execute_incr(const std::vector<std::string>& args,
                                Store& store);

// Handles MULTI and returns a RESP simple string on success.
static std::string execute_multi(const std::vector<std::string>& args,
                                 TransactionContext& transaction);

// Executes queued commands if all watched keys remain unmodified.
//
// Parameters:
//   - args: The parsed EXEC command.
//   - store: The shared storage engine.
//   - transaction: The current client's transaction context.
//
// Ensures:
//   - Rejects EXEC if no transaction is active.
//   - Aborts the transaction if any watched version has changed.
//   - Executes queued commands in order if no conflict exists.
//   - Returns a RESP null array if the transaction is aborted.
//   - Returns an array of command results on successful execution.
//   - Clears transaction and watch state when the transaction ends.
static std::string execute_exec(const std::vector<std::string>& args,
                                Store& store, TransactionContext& transaction,
                                const ServerConfig& config,
                                ReplicationState& replication,
                                ReplicationManager* replication_manager);

// Aborts the current transaction without executing its queued commands.
static std::string execute_discard(const std::vector<std::string>& args,
                                   TransactionContext& transaction);

// Records the current modification version of a watched key.
//
// Parameters:
//   - args: The parsed WATCH command and its key.
//   - store: The shared storage engine.
//   - transaction: The current client's transaction context.
//
// Ensures:
//   - Records the key's version when it is first watched.
//   - Preserves the original version if the key is already watched.
//   - Rejects WATCH inside an active transaction.
//   - Does not modify shared storage.
//   - Returns a RESP success or error response.
static std::string execute_watch(const std::vector<std::string>& args,
                                 Store& store, TransactionContext& transaction);

// Clears all watched keys associated with the current client.
//
// Parameters:
//   - args: The parsed UNWATCH command.
//   - transaction: The current client's transaction context.
//
// Ensures:
//   - Clears all previously watched keys on success.
//   - Preserves queued commands and the transaction's active state.
//   - Does not modify shared storage or key versions.
//   - Returns a RESP success or argument error response.
static std::string execute_unwatch(const std::vector<std::string>& args,
                                   TransactionContext& transaction);

// Returns server information, including its role and replication state.
//
// Parameters:
//   args: Parsed INFO command and its arguments.
//   config: Server configuration containing its role.
//   replication: Current replication ID and offset.
//
// Returns:
//   Replication information as a RESP bulk string,
//   or a RESP error if the argument count is invalid.
//
// Note:
//   Does not modify server configuration or replication state.
static std::string execute_info(const std::vector<std::string>& args,
                                const ServerConfig& config,
                                const ReplicationState& replication);

// Processes replication configuration commands or generates acknowledgements.
//
// Parameters:
//   - args: The REPLCONF command, subcommand, and argument.
//   - replication: The server's current replication state.
//
// Ensures:
//   - Generates an ACK response for GETACK requests.
//   - Returns an acknowledgement action for incoming ACK commands.
//   - Preserves existing replication handshake behavior.
//   - Does not directly modify replica connection state.
static CommandResult execute_replconf(const std::vector<std::string>& args,
                                      const ReplicationState& replication);

// Generates a full synchronization response using the master's
// current replication metadata.
//
// Parameters:
//   - args: The PSYNC command and its arguments.
//   - replication: The server's current replication metadata.
//
// Ensures:
//   - Returns a RESP simple string containing FULLRESYNC,
//     the replication ID, and the replication offset.
//   - Does not modify replication state.
//   - Does not transfer the database snapshot.
static CommandResult execute_psync(const std::vector<std::string>& args,
                                   const ReplicationState& replication);

// Retrieves the requested server configuration parameter.
//
// Parameters:
//   - args: The CONFIG command, subcommand, and parameter name.
//   - config: The server's current configuration.
//
// Ensures:
//   - Returns the requested parameter as a RESP array.
//   - Does not modify the server configuration.
static std::string execute_config(const std::vector<std::string>& args,
                                  const ServerConfig& config);

// Executes the WAIT command and returns the number of replicas
// that have acknowledged the target replication offset.
//
// Parameters:
//   - args: The WAIT command, required replica count, and timeout.
//   - replication_manager: The manager responsible for replica
//     connections and acknowledgement tracking.
//   - replication: The master's current replication state.
//
// Ensures:
//   - Parses the requested replica count and timeout.
//   - Delegates acknowledgement waiting to ReplicationManager.
//   - Returns the actual acknowledgement count as a RESP integer.
static std::string execute_wait(const std::vector<std::string>& args,
                                ReplicationManager& replication_manager,
                                ReplicationState& replication);

// Executes the KEYS command.
//
// Parameters:
//   - args: The command name and requested key pattern.
//   - store: The storage engine.
//
// Ensures:
//   - Supports the "*" pattern.
//   - Returns matching non-expired keys as a RESP array.
//   - Returns a RESP error for invalid arguments.
static std::string execute_keys(const std::vector<std::string>& args,
                                Store& store);

// Registers the current client as a subscriber to a channel.
//
// Parameters:
//   - args: The SUBSCRIBE command and its channel name.
//   - subscription: The current client's subscription state.
//
// Ensures:
//   - Registers the requested channel without duplicates.
//   - Returns a RESP subscription acknowledgement.
static std::string execute_subscribe(
    const std::vector<std::string>& args, SubscriptionContext& subscription,
    PubSubManager& pubsub_manager,
    const std::shared_ptr<Socket>& connection_socket);

// Returns the number of clients subscribed to the specified channel.
//
// Parameters:
//   - args: The PUBLISH command, channel name, and message.
//   - pubsub_manager: Shared server-wide subscription registry.
//
// Ensures:
//   - Returns the subscriber count as a RESP integer.
//   - Returns zero if the channel has no subscribers.
//   - Does not modify the subscription registry.
//   - Does not deliver messages to subscribers.
static std::string execute_publish(const std::vector<std::string>& args,
                                   PubSubManager& pubsub_manager);

// Removes a channel subscription and returns a RESP acknowledgement.
//
// Parameters:
//   - args: The UNSUBSCRIBE command and channel name.
//   - subscription: The client's local subscription state.
//   - pubsub_manager: The shared subscription registry.
//
// Ensures:
//   - Removes the subscription from both local and shared state.
//   - Preserves all other channel subscriptions.
//   - Returns the remaining subscription count.
//   - Does not close the client's socket.
static std::string execute_unsubscribe(const std::vector<std::string>& args,
                                       SubscriptionContext& subscription,
                                       PubSubManager& pubsub_manager);

// Executes ZADD and returns the number of newly inserted members.
//
// Parameters:
//   - args: Command name, key, score and member.
//   - store: The shared storage engine.
//
// Ensures:
//   - Parses the numerical score.
//   - Inserts or updates the specified member.
//   - Returns a RESP integer or an appropriate error response.
static std::string execute_zadd(const std::vector<std::string>& args,
                                Store& store);

// Executes ZRANK and returns a member's rank or an appropriate response.
//
// Parameters:
//   - args: Command name, key and member.
//   - store: The shared storage engine.
//
// Ensures:
//   - Returns a RESP integer if the member exists.
//   - Returns a null bulk string if the key or member is absent.
//   - Returns an error for invalid arguments or incompatible data types.
static std::string execute_zrank(const std::vector<std::string>& args,
                                 Store& store);

// Executes ZRANGE and returns a RESP array or an error.
//
// Parameters:
//   - args: Command name, key, start and stop indexes.
//   - store: The shared storage engine.
//
// Ensures:
//   - Parses non-negative integer indexes.
//   - Returns members within the inclusive range.
//   - Returns an empty RESP array for missing keys or empty ranges.
//   - Returns an error for invalid arguments or incompatible data types.
static std::string execute_zrange(const std::vector<std::string>& args,
                                  Store& store);

// Executes ZCARD and returns the cardinality or a RESP error.
//
// Parameters:
//   - args: Command name and sorted set key.
//   - store: The shared storage engine.
//
// Ensures:
//   - Returns a RESP integer containing the cardinality.
//   - Returns zero for a missing key.
//   - Returns an error for invalid arguments or incompatible types.
static std::string execute_zcard(const std::vector<std::string>& args,
                                 Store& store);

// Executes ZSCORE and returns a RESP bulk string or an error.
//
// Parameters:
//   - args: Command name, sorted set key and member.
//   - store: The shared storage engine.
//
// Ensures:
//   - Returns the member's score as a RESP bulk string.
//   - Returns a null bulk string if the key or member is missing.
//   - Returns an error for invalid arguments or incompatible types.
static std::string execute_zscore(const std::vector<std::string>& args,
                                  Store& store);

// Executes the ZREM command to remove a member from a sorted set.
//
// Parameters:
//   - args: Command name, sorted set key, and member to remove.
//   - store: The shared storage engine.
//
// Ensures:
//   - Returns a RESP integer of 1 if the member is removed.
//   - Returns a RESP integer of 0 if the key or member does not exist.
//   - Returns a WRONGTYPE error if the key is not a sorted set.
//   - Returns an error if the argument count is invalid.
static std::string execute_zrem(const std::vector<std::string>& args,
                                Store& store);

// Determines whether a command is allowed in subscribed mode.
//
// Parameters:
//   - command: The normalized command name in uppercase.
//
// Requires:
//   - command is already normalized to uppercase.
//
// Ensures:
//   - Returns true if the command is permitted in subscribed mode.
//   - Returns false otherwise.
static bool is_allowed_in_subscribed_mode(const std::string& command);

// ============================================================
// Public Command Dispatcher
// ============================================================

// Executes or queues a command using the server's configuration.
CommandResult execute_command(
    const std::vector<std::string>& args, Store& store,
    TransactionContext& transaction, const ServerConfig& config,
    ReplicationState& replication, ReplicationManager* replication_manager,
    SubscriptionContext* subscription, PubSubManager* pubsub_manager,
    const std::shared_ptr<Socket>& connection_socket) {
  if (args.empty()) {
    return {"-ERR empty command\r\n"};
  }

  const CommandType command = parse_command_type(args[0]);

  // Replication handshakes cannot be queued inside a transaction.
  if (transaction.active && command == CommandType::PSYNC) {
    return {"-ERR PSYNC inside MULTI is not allowed\r\n"};
  }

  // Queue commands while a transaction is active.
  if (transaction.active && command != CommandType::MULTI &&
      command != CommandType::EXEC && command != CommandType::DISCARD &&
      command != CommandType::WATCH) {
    transaction.queued_commands.push_back(args);

    return {"+QUEUED\r\n"};
  }

  if (subscription && subscription->is_subscribed() &&
      !is_allowed_in_subscribed_mode(args[0])) {
    return {"-ERR Can't execute '" + args[0] + "' in subscribed mode\r\n"};
  }

  switch (command) {
    case CommandType::PING:
      return {execute_ping(args, subscription)};

    case CommandType::ECHO:
      return {execute_echo(args)};

    case CommandType::SET: {
      std::string response = execute_set(args, store);

      const bool should_propagate = (response == "+OK\r\n");

      return {
          std::move(response),
          ConnectionAction::NONE,
          should_propagate,
      };
    }

    case CommandType::GET:
      return {execute_get(args, store)};

    case CommandType::RPUSH:
      return {execute_rpush(args, store)};

    case CommandType::LPUSH:
      return {execute_lpush(args, store)};

    case CommandType::LRANGE:
      return {execute_lrange(args, store)};

    case CommandType::LLEN:
      return {execute_llen(args, store)};

    case CommandType::LPOP:
      return {execute_lpop(args, store)};

    case CommandType::BLPOP:
      return {execute_blpop(args, store)};

    case CommandType::TYPE:
      return {execute_type(args, store)};

    case CommandType::XADD:
      return {execute_xadd(args, store)};

    case CommandType::XRANGE:
      return {execute_xrange(args, store)};

    case CommandType::XREAD:
      return {execute_xread(args, store)};

    case CommandType::INCR:
      return {execute_incr(args, store)};

    case CommandType::MULTI:
      return {execute_multi(args, transaction)};

    case CommandType::EXEC:
      return {execute_exec(args, store, transaction, config, replication,
                           replication_manager)};

    case CommandType::DISCARD:
      return {execute_discard(args, transaction)};

    case CommandType::WATCH:
      return {execute_watch(args, store, transaction)};

    case CommandType::UNWATCH:
      return {execute_unwatch(args, transaction)};

    case CommandType::INFO:
      return {execute_info(args, config, replication)};

    case CommandType::REPLCONF:
      return execute_replconf(args, replication);

    case CommandType::PSYNC:
      if (config.role != ServerRole::MASTER) {
        return {"-ERR PSYNC requires a master server\r\n"};
      }

      return execute_psync(args, replication);

    case CommandType::CONFIG:
      return {execute_config(args, config)};

    case CommandType::WAIT:
      return {execute_wait(args, *replication_manager, replication)};

    case CommandType::KEYS:
      return {execute_keys(args, store)};

    case CommandType::SUBSCRIBE:
      if (!subscription || !pubsub_manager || !connection_socket) {
        return {"-ERR Pub/Sub unavailable\r\n"};
      }

      return {execute_subscribe(args, *subscription, *pubsub_manager,
                                connection_socket)};

    case CommandType::PUBLISH:
      if (!pubsub_manager) {
        return {"-ERR Pub/Sub unavailable\r\n"};
      }

      return {execute_publish(args, *pubsub_manager)};

    case CommandType::UNSUBSCRIBE:
      if (!subscription || !pubsub_manager) {
        return {"-ERR Pub/Sub unavailable\r\n"};
      }

      return {execute_unsubscribe(args, *subscription, *pubsub_manager)};

    case CommandType::ZADD:
      return {execute_zadd(args, store)};

    case CommandType::ZRANK:
      return {execute_zrank(args, store)};

    case CommandType::ZRANGE:
      return {execute_zrange(args, store)};

    case CommandType::ZCARD:
      return {execute_zcard(args, store)};

    case CommandType::ZSCORE:
      return {execute_zscore(args, store)};

    case CommandType::ZREM:
      return {execute_zrem(args, store)};

    case CommandType::UNKNOWN:
    default:
      return {"-ERR unknown command\r\n"};
  }
}

// Returns whether the command belongs to the supported write commands.
bool is_write_command(std::string_view command) {
  return command == "SET" || command == "INCR" || command == "LPUSH" ||
         command == "RPUSH" || command == "LPOP" || command == "BLPOP" ||
         command == "XADD";
}

// ============================================================
// Internal Helpers
// ============================================================

// Returns an uppercase copy of the given string.
static std::string normalize(std::string_view input) {
  std::string normalized(input);

  for (char& ch : normalized) {
    ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
  }

  return normalized;
}

// Identifies a Redis command from its name.
static CommandType parse_command_type(std::string_view command) {
  const std::string normalized = normalize(command);

  if (normalized == "PING") {
    return CommandType::PING;
  } else if (normalized == "ECHO") {
    return CommandType::ECHO;
  } else if (normalized == "SET") {
    return CommandType::SET;
  } else if (normalized == "GET") {
    return CommandType::GET;
  } else if (normalized == "RPUSH") {
    return CommandType::RPUSH;
  } else if (normalized == "LPUSH") {
    return CommandType::LPUSH;
  } else if (normalized == "LRANGE") {
    return CommandType::LRANGE;
  } else if (normalized == "LLEN") {
    return CommandType::LLEN;
  } else if (normalized == "LPOP") {
    return CommandType::LPOP;
  } else if (normalized == "BLPOP") {
    return CommandType::BLPOP;
  } else if (normalized == "TYPE") {
    return CommandType::TYPE;
  } else if (normalized == "XADD") {
    return CommandType::XADD;
  } else if (normalized == "XRANGE") {
    return CommandType::XRANGE;
  } else if (normalized == "XREAD") {
    return CommandType::XREAD;
  } else if (normalized == "INCR") {
    return CommandType::INCR;
  } else if (normalized == "MULTI") {
    return CommandType::MULTI;
  } else if (normalized == "EXEC") {
    return CommandType::EXEC;
  } else if (normalized == "DISCARD") {
    return CommandType::DISCARD;
  } else if (normalized == "WATCH") {
    return CommandType::WATCH;
  } else if (normalized == "UNWATCH") {
    return CommandType::UNWATCH;
  } else if (normalized == "INFO") {
    return CommandType::INFO;
  } else if (normalized == "REPLCONF") {
    return CommandType::REPLCONF;
  } else if (normalized == "PSYNC") {
    return CommandType::PSYNC;
  } else if (normalized == "CONFIG") {
    return CommandType::CONFIG;
  } else if (normalized == "WAIT") {
    return CommandType::WAIT;
  } else if (normalized == "KEYS") {
    return CommandType::KEYS;
  } else if (normalized == "SUBSCRIBE") {
    return CommandType::SUBSCRIBE;
  } else if (normalized == "PUBLISH") {
    return CommandType::PUBLISH;
  } else if (normalized == "UNSUBSCRIBE") {
    return CommandType::UNSUBSCRIBE;
  } else if (normalized == "ZADD") {
    return CommandType::ZADD;
  } else if (normalized == "ZRANK") {
    return CommandType::ZRANK;
  } else if (normalized == "ZRANGE") {
    return CommandType::ZRANGE;
  } else if (normalized == "ZCARD") {
    return CommandType::ZCARD;
  } else if (normalized == "ZSCORE") {
    return CommandType::ZSCORE;
  } else if (normalized == "ZREM") {
    return CommandType::ZREM;
  }

  return CommandType::UNKNOWN;
}

// ============================================================
// Connection Command Handlers
// ============================================================

// Executes PING.
static std::string execute_ping(const std::vector<std::string>& args,
                                SubscriptionContext* subscription) {
  if (args.size() != 1) {
    return "-ERR wrong number of arguments for 'PING' command\r\n";
  }

  if (subscription && subscription->is_subscribed()) {
    return resp::encode_array({"pong", ""});
  }

  return "+PONG\r\n";
}

// Executes ECHO.
static std::string execute_echo(const std::vector<std::string>& args) {
  if (args.size() != 2) {
    return "-ERR wrong number of arguments for 'ECHO' command\r\n";
  }

  return resp::encode_bulk_string(args[1]);
}

// ============================================================
// String Command Handlers
// ============================================================

// Executes SET with an optional expiration time.
static std::string execute_set(const std::vector<std::string>& args,
                               Store& store) {
  if (args.size() == 3) {
    store.set(args[1], args[2]);
    return "+OK\r\n";
  }

  if (args.size() == 5) {
    const std::string option = normalize(args[3]);
    const auto ttl = std::stoll(args[4]);

    if (option == "PX") {
      store.set(args[1], args[2], std::chrono::milliseconds(ttl));
    } else if (option == "EX") {
      store.set(args[1], args[2], std::chrono::seconds(ttl));
    } else {
      return "-ERR syntax error\r\n";
    }

    return "+OK\r\n";
  }

  return "-ERR wrong number of arguments for 'SET' command\r\n";
}

// Executes GET.
static std::string execute_get(const std::vector<std::string>& args,
                               Store& store) {
  if (args.size() != 2) {
    return "-ERR wrong number of arguments for 'GET' command\r\n";
  }

  const auto value = store.get(args[1]);

  if (!value.has_value()) {
    return "$-1\r\n";
  }

  return resp::encode_bulk_string(*value);
}

// ============================================================
// List Command Handlers
// ============================================================

// Executes RPUSH.
static std::string execute_rpush(const std::vector<std::string>& args,
                                 Store& store) {
  if (args.size() < 3) {
    return "-ERR wrong number of arguments for 'RPUSH' command\r\n";
  }

  const auto elements = std::span<const std::string>(args).subspan(2);

  const std::size_t list_length = store.rpush(args[1], elements);

  return resp::encode_integer(static_cast<std::int64_t>(list_length));
}

// Executes LPUSH.
static std::string execute_lpush(const std::vector<std::string>& args,
                                 Store& store) {
  if (args.size() < 3) {
    return "-ERR wrong number of arguments for 'LPUSH' command\r\n";
  }

  const auto elements = std::span<const std::string>(args).subspan(2);

  const std::size_t list_length = store.lpush(args[1], elements);

  return resp::encode_integer(static_cast<std::int64_t>(list_length));
}

// Executes LRANGE.
static std::string execute_lrange(const std::vector<std::string>& args,
                                  Store& store) {
  if (args.size() != 4) {
    return "-ERR wrong number of arguments for 'LRANGE' command\r\n";
  }

  const std::int64_t start = std::stoll(args[2]);
  const std::int64_t stop = std::stoll(args[3]);

  const auto values = store.lrange(args[1], start, stop);

  return resp::encode_array(values);
}

// Executes LLEN.
static std::string execute_llen(const std::vector<std::string>& args,
                                Store& store) {
  if (args.size() != 2) {
    return "-ERR wrong number of arguments for 'LLEN' command\r\n";
  }

  const std::size_t list_length = store.llen(args[1]);

  return resp::encode_integer(static_cast<std::int64_t>(list_length));
}

// Executes LPOP.
static std::string execute_lpop(const std::vector<std::string>& args,
                                Store& store) {
  if (args.size() == 2) {
    const auto first_elem = store.lpop(args[1]);

    if (!first_elem.has_value()) {
      return "$-1\r\n";
    }

    return resp::encode_bulk_string(*first_elem);
  } else if (args.size() == 3) {
    // Check if the count is negative
    const std::int64_t count = std::stoll(args[2]);

    if (count < 0) {
      return "-ERR value is out of range, must be positive\r\n";
    }

    const std::vector<std::string> removed_elements =
        store.lpop(args[1], static_cast<std::size_t>(count));

    return resp::encode_array(removed_elements);
  }

  return "-ERR wrong number of arguments for 'LPOP' command\r\n";
}

// Executes BLPOP.
static std::string execute_blpop(const std::vector<std::string>& args,
                                 Store& store) {
  if (args.size() != 3) {
    return "-ERR wrong number of arguments for 'BLPOP' command\r\n";
  }

  const std::string& key = args[1];

  const auto timeout = std::chrono::duration<double>(stod(args[2]));

  const auto value = store.blpop(key, timeout);

  if (!value.has_value()) {
    return "*-1\r\n";
  }

  return resp::encode_array({key, *value});
}

static std::string execute_type(const std::vector<std::string>& args,
                                Store& store) {
  if (args.size() != 2) {
    return "-ERR wrong number of arguments for 'TYPE' command\r\n";
  }

  const std::string& key = args[1];

  const ValueType type = store.type(key);

  switch (type) {
    case ValueType::STRING:
      return resp::encode_simple_string("string");

    case ValueType::LIST:
      return resp::encode_simple_string("list");

    case ValueType::STREAM:
      return resp::encode_simple_string("stream");

    case ValueType::NONE:
      return resp::encode_simple_string("none");
  }

  return "-ERR unknown value type\r\n";
}

static std::string execute_xadd(const std::vector<std::string>& args,
                                Store& store) {
  if (args.size() < 5 || (args.size() - 3) % 2 != 0) {
    return "-ERR wrong number of arguments for 'XADD' command\r\n";
  }

  const std::string& key = args[1];

  const std::string& id = args[2];

  StreamFields fields;

  fields.reserve((args.size() - 3) / 2);

  for (std::size_t i = 3; i < args.size() - 1; i += 2) {
    fields.emplace_back(args[i], args[i + 1]);
  }

  const auto value = store.xadd(key, id, std::move(fields));

  if (const auto* inserted_id = std::get_if<std::string>(&value)) {
    return resp::encode_bulk_string(*inserted_id);
  } else if (const auto* error = std::get_if<XAddError>(&value)) {
    switch (*error) {
      case XAddError::ZERO_ID:
        return "-ERR The ID specified in XADD must be greater than 0-0\r\n";
      case XAddError::ID_NOT_INCREASING:
        return "-ERR The ID specified in XADD is equal or smaller than the "
               "target stream top item\r\n";
      case XAddError::WRONG_TYPE:
        return "-WRONGTYPE Operation against a key holding the wrong kind of "
               "value\r\n";
      case XAddError::INVALID_ID:
        return "-ERR Invalid stream ID specified as stream command "
               "argument\r\n";
    }
  }

  return "-ERR unknown XADD result\r\n";
}

static std::string execute_xrange(const std::vector<std::string>& args,
                                  Store& store) {
  if (args.size() != 4) {
    return "-ERR wrong number of arguments for "
           "'XRANGE' command\r\n";
  }

  const auto result = store.xrange(args[1], args[2], args[3]);

  if (auto* stream = std::get_if<std::vector<StreamEntry>>(&result)) {
    return resp::encode_stream_entries(*stream);
  }

  switch (std::get<XRangeError>(result)) {
    case XRangeError::WRONG_TYPE:
      return "-WRONGTYPE Operation against a key holding "
             "the wrong kind of value\r\n";

    case XRangeError::INVALID_ID:
      return "-ERR Invalid stream ID specified as stream "
             "command argument\r\n";
  }

  return "-ERR unknown XRANGE result\r\n";
}

static std::string execute_xread(const std::vector<std::string>& args,
                                 Store& store) {
  if (args.size() < 4) {
    return "-ERR wrong number of arguments for "
           "'XREAD' command\r\n";
  }

  std::optional<std::chrono::milliseconds> timeout;
  std::size_t pos = 1;

  // Parse the optional BLOCK argument.
  if (normalize(args[pos]) == "BLOCK") {
    if (args.size() < 6) {
      return "-ERR syntax error\r\n";
    }

    try {
      std::size_t consumed = 0;
      const auto milliseconds = std::stoll(args[pos + 1], &consumed);

      if (consumed != args[pos + 1].size() || milliseconds < 0) {
        return "-ERR invalid timeout\r\n";
      }

      timeout = std::chrono::milliseconds(milliseconds);
    } catch (const std::exception&) {
      return "-ERR invalid timeout\r\n";
    }

    pos += 2;
  }  // Locate the STREAMS argument.
  if (normalize(args[pos]) != "STREAMS") {
    return "-ERR syntax error\r\n";
  }

  ++pos;

  // The number of keys must equal the number of IDs.
  if ((args.size() - pos) % 2 != 0) {
    return "-ERR Unbalanced XREAD list of streams: "
           "for each stream key an ID or '$' must be specified\r\n";
  }

  const std::size_t stream_count = (args.size() - pos) / 2;

  const auto keys_begin = args.begin() + pos;
  const auto ids_begin = keys_begin + stream_count;

  // Extract stream keys and their corresponding IDs.
  const std::vector<std::string> keys(keys_begin, ids_begin);
  const std::vector<std::string> ids(ids_begin, args.end());

  const auto result = store.xread(keys, ids, timeout);

  if (const auto* streams =
          std::get_if<std::vector<StreamReadResult>>(&result)) {
    return resp::encode_stream_read(*streams);
  }

  switch (std::get<XReadError>(result)) {
    case XReadError::WRONG_TYPE:
      return "-WRONGTYPE Operation against a key holding "
             "the wrong kind of value\r\n";

    case XReadError::INVALID_ID:
      return "-ERR Invalid stream ID specified as stream "
             "command argument\r\n";
  }

  return "-ERR unknown XREAD result\r\n";
}

static std::string execute_incr(const std::vector<std::string>& args,
                                Store& store) {
  if (args.size() != 2) {
    return "-ERR wrong number of arguments for "
           "'INCR' command\r\n";
  }
  const std::string& key = args[1];

  IncrResult result = store.incr(key);

  if (const std::int64_t* value = std::get_if<std::int64_t>(&result)) {
    return resp::encode_integer(*value);
  }

  switch (std::get<IncrError>(result)) {
    case IncrError::WRONG_TYPE:
      return "-WRONGTYPE Operation against a key holding "
             "the wrong kind of value\r\n";

    case IncrError::INVALID_INTEGER:
      return "-ERR value is not an integer or out of range\r\n";

    case IncrError::INTEGER_OVERFLOW:
      return "-ERR increment or decrement would overflow\r\n";
  }

  return "-ERR unknown INCR result\r\n";
}

static std::string execute_multi(const std::vector<std::string>& args,
                                 TransactionContext& transaction) {
  if (args.size() != 1) {
    return "-ERR wrong number of arguments for "
           "'MULTI' command\r\n";
  }

  transaction.active = true;

  return "+OK\r\n";
}

static std::string execute_exec(const std::vector<std::string>& args,
                                Store& store, TransactionContext& transaction,
                                const ServerConfig& config,
                                ReplicationState& replication,
                                ReplicationManager* replication_manager) {
  if (args.size() != 1) {
    return "-ERR wrong number of arguments for "
           "'EXEC' command\r\n";
  }

  if (!transaction.active) {
    return "-ERR EXEC without MULTI\r\n";
  }

  // Validate all watched versions before executing queued commands.
  for (const auto& [key, observed_version] : transaction.watched_keys) {
    if (observed_version != store.get_key_version(key)) {
      transaction.active = false;
      transaction.queued_commands.clear();
      transaction.watched_keys.clear();

      return "*-1\r\n";
    }
  }

  // Leave transaction mode so queued commands execute immediately.d
  transaction.active = false;

  std::string response =
      "*" + std::to_string(transaction.queued_commands.size()) + "\r\n";

  // Execute queued commands in their original order.
  for (const auto& command : transaction.queued_commands) {
    response += execute_command(command, store, transaction, config,
                                replication, replication_manager)
                    .response;
  }

  // Reset transaction and watch state after successful execution.
  transaction.queued_commands.clear();
  transaction.watched_keys.clear();

  return response;
}

static std::string execute_discard(const std::vector<std::string>& args,
                                   TransactionContext& transaction) {
  if (args.size() != 1) {
    return "-ERR wrong number of arguments for "
           "'DISCARD' command\r\n";
  }

  if (!transaction.active) {
    return "-ERR DISCARD without MULTI\r\n";
  }

  transaction.active = false;

  transaction.queued_commands.clear();

  transaction.watched_keys.clear();

  return "+OK\r\n";
}

static std::string execute_watch(const std::vector<std::string>& args,
                                 Store& store,
                                 TransactionContext& transaction) {
  if (args.size() < 2) {
    return "-ERR wrong number of arguments for "
           "'WATCH' command\r\n";
  }

  if (transaction.active) {
    return "-ERR WATCH inside MULTI is not allowed\r\n";
  }

  for (std::size_t i = 1; i < args.size(); ++i) {
    transaction.watched_keys.try_emplace(args[i],
                                         store.get_key_version(args[i]));
  }

  return "+OK\r\n";
}

static std::string execute_unwatch(const std::vector<std::string>& args,
                                   TransactionContext& transaction) {
  if (args.size() != 1) {
    return "-ERR wrong number of arguments "
           "for "
           "'UNWATCH' command\r\n";
  }

  transaction.watched_keys.clear();

  return "+OK\r\n";
}

static std::string execute_info(const std::vector<std::string>& args,
                                const ServerConfig& config,
                                const ReplicationState& replication) {
  if (args.size() != 2) {
    return "-ERR wrong number of arguments "
           "for "
           "'INFO' command\r\n";
  }

  const std::string& section = args[1];
  std::string info;
  if (section == "replication") {
    if (config.role == ServerRole::MASTER) {
      info += "role:master";
    } else if (config.role == ServerRole::REPLICA) {
      info += "role:slave";
    }
  }
  info += "master_replid:" + replication.replication_id;
  info += "master_repl_offset:" +
          std::to_string(replication.offset.load(std::memory_order_relaxed));

  return resp::encode_bulk_string(info);
}

static CommandResult execute_replconf(const std::vector<std::string>& args,
                                      const ReplicationState& replication) {
  if (args.size() != 3) {
    return {
        "-ERR wrong number of arguments "
        "for "
        "'REPLCONF' command\r\n"};
  }

  const std::string& subcommand = normalize(args[1]);

  if (subcommand == "GETACK") {
    return {resp::encode_array({"REPLCONF", "ACK",
                                std::to_string(replication.offset.load(
                                    std::memory_order_relaxed))}),
            ConnectionAction::NONE, false, true};
  } else if (subcommand == "ACK") {
    return CommandResult{.response = "",
                         .action = ConnectionAction::ACKNOWLEDGE_REPLICA,
                         .ack_offset = std::stoull(args[2])};
  }

  // Acknowledges other replication configuration commands.
  return {"+OK\r\n"};
}

static CommandResult execute_psync(const std::vector<std::string>& args,
                                   const ReplicationState& replication) {
  if (args.size() != 3) {
    return {
        "-ERR wrong number of arguments "
        "for "
        "'PSYNC' command\r\n"};
  }

  std::string response = resp::encode_simple_string(
      "FULLRESYNC " + replication.replication_id + " 0");

  response += resp::encode_rdb_transfer(rdb::empty_snapshot());

  return {response, ConnectionAction::REGISTER_REPLICA};
}

static std::string execute_config(const std::vector<std::string>& args,
                                  const ServerConfig& config) {
  if (args.size() != 3) {
    return "-ERR wrong number of arguments "
           "for "
           "'CONFIG' command\r\n";
  }

  const std::string& subcommand = normalize(args[1]);

  const std::string& parameter = args[2];

  if (subcommand != "GET") {
    return "-ERR unsupported CONFIG subcommand\r\n";
  }

  if (parameter == "dir") {
    return resp::encode_array({parameter, config.dir});
  } else if (parameter == "dbfilename") {
    return resp::encode_array({parameter, config.dbfilename});
  } else if (parameter == "appendonly") {
    return resp::encode_array({parameter, config.appendonly});
  } else if (parameter == "appenddirname") {
    return resp::encode_array({parameter, config.appenddirname});
  } else if (parameter == "appendfilename") {
    return resp::encode_array({parameter, config.appendfilename});
  } else if (parameter == "appendfsync") {
    return resp::encode_array({parameter, config.appendfsync});
  }

  return resp::encode_array({});
}

static std::string execute_wait(const std::vector<std::string>& args,
                                ReplicationManager& replication_manager,
                                ReplicationState& replication) {
  if (args.size() != 3) {
    return "-ERR wrong number of arguments "
           "for "
           "'WAIT' command\r\n";
  }

  std::size_t required_replicas = static_cast<std::size_t>(std::stoi(args[1]));

  std::chrono::milliseconds timeout{stoi(args[2])};

  std::size_t acknowledged = replication_manager.wait_for_acknowledgements(
      required_replicas, timeout, replication);

  return resp::encode_integer(acknowledged);
}

static std::string execute_keys(const std::vector<std::string>& args,
                                Store& store) {
  if (args.size() != 2) {
    return "-ERR wrong number of arguments "
           "for "
           "'KEYS' command\r\n";
  }

  std::vector<std::string> keys = store.keys();

  return resp::encode_array(keys);
}

static std::string execute_subscribe(
    const std::vector<std::string>& args, SubscriptionContext& subscription,
    PubSubManager& pubsub_manager,
    const std::shared_ptr<Socket>& connection_socket) {
  if (args.size() != 2) {
    return "-ERR wrong number of arguments "
           "for "
           "'SUBSCRIBE' command\r\n";
  }

  const std::string& channel = args[1];

  subscription.channels.insert(channel);

  pubsub_manager.subscribe(subscription.client_id, connection_socket, channel);

  return resp::encode_subscription_response("subscribe", channel,
                                            subscription.channels.size());
}

static std::string execute_publish(const std::vector<std::string>& args,
                                   PubSubManager& pubsub_manager) {
  if (args.size() != 3) {
    return "-ERR wrong number of arguments "
           "for "
           "'PUBLISH' command\r\n";
  }

  const std::string& channel = args[1];

  const std::string& message = args[2];

  return resp::encode_integer(pubsub_manager.publish(channel, message));
}

// Removes a channel subscription and returns a RESP acknowledgement.
static std::string execute_unsubscribe(const std::vector<std::string>& args,
                                       SubscriptionContext& subscription,
                                       PubSubManager& pubsub_manager) {
  if (args.size() != 2) {
    return "-ERR wrong number of arguments for 'UNSUBSCRIBE' command\r\n";
  }

  const std::string& channel = args[1];

  pubsub_manager.unsubscribe(subscription.client_id, channel);

  subscription.channels.erase(channel);

  return resp::encode_subscription_response("unsubscribe", channel,
                                            subscription.channels.size());
}

// Executes ZADD and returns a RESP integer or error response.
static std::string execute_zadd(const std::vector<std::string>& args,
                                Store& store) {
  if (args.size() != 4) {
    return "-ERR wrong number of arguments for 'ZADD' command\r\n";
  }

  const std::string& key = args[1];
  const std::string& score = args[2];
  const std::string& member = args[3];

  const auto result = store.zadd(key, member, score);

  if (const auto* inserted = std::get_if<bool>(&result)) {
    return resp::encode_integer(*inserted);
  } else if (const auto* error = std::get_if<ZAddError>(&result)) {
    switch (*error) {
      case ZAddError::WRONG_TYPE:
        return "-WRONGTYPE Operation against a key holding the wrong kind of "
               "value\r\n";

      case ZAddError::INVALID_SCORE:
        return "-ERR value is not a valid float\r\n";
    }
  }

  return "-ERR unknown ZADD result\r\n";
}

// Executes ZRANK and returns a member's rank or an appropriate response.
static std::string execute_zrank(const std::vector<std::string>& args,
                                 Store& store) {
  if (args.size() != 3) {
    return "-ERR wrong number of arguments for 'ZRANK' command\r\n";
  }

  const std::string& key = args[1];
  const std::string& member = args[2];

  const auto result = store.zrank(key, member);

  if (const auto* rank = std::get_if<std::optional<std::size_t>>(&result)) {
    if (!rank->has_value()) {
      return "$-1\r\n";
    }

    return resp::encode_integer(rank->value());
  } else if (const auto* error = std::get_if<ZRankError>(&result)) {
    switch (*error) {
      case ZRankError::WRONG_TYPE:
        return "-WRONGTYPE Operation against a key holding the wrong kind of "
               "value\r\n";
    }
  }

  return "-ERR unknown ZRANK result\r\n";
}

static std::string execute_zrange(const std::vector<std::string>& args,
                                  Store& store) {
  if (args.size() != 4) {
    return "-ERR wrong number of arguments for 'ZRANGE' command\r\n";
  }

  const std::string& key = args[1];

  std::int64_t start;
  std::int64_t stop;

  const auto [start_ptr, start_ec] =
      std::from_chars(args[2].data(), args[2].data() + args[2].size(), start);

  const auto [stop_ptr, stop_ec] =
      std::from_chars(args[3].data(), args[3].data() + args[3].size(), stop);

  if (start_ec != std::errc{} || stop_ec != std::errc{} ||
      start_ptr != args[2].data() + args[2].size() ||
      stop_ptr != args[3].data() + args[3].size()) {
    return "-ERR value is not an integer or out of range\r\n";
  }

  const auto result = store.zrange(key, start, stop);

  if (const auto* members = std::get_if<std::vector<std::string>>(&result)) {
    return resp::encode_array(*members);
  } else if (const auto* error = std::get_if<ZRangeError>(&result)) {
    switch (*error) {
      case ZRangeError::WRONG_TYPE:
        return "-WRONGTYPE Operation against a key holding the wrong kind of "
               "value\r\n";
    }
  }

  return "-ERR unknown ZRANGE result\r\n";
}

static std::string execute_zcard(const std::vector<std::string>& args,
                                 Store& store) {
  if (args.size() != 2) {
    return "-ERR wrong number of arguments for 'ZCARD' command\r\n";
  }

  const std::string& key = args[1];

  const auto result = store.zcard(key);

  if (const auto* count = std::get_if<std::size_t>(&result)) {
    return resp::encode_integer(*count);
  } else if (const auto* error = std::get_if<ZCardError>(&result)) {
    switch (*error) {
      case ZCardError::WRONG_TYPE:
        return "-WRONGTYPE Operation against a key holding the wrong kind of "
               "value\r\n";
    }
  }

  return "-ERR unknown ZCARD result\r\n";
}

// Executes ZSCORE and returns a RESP bulk string or an error.
static std::string execute_zscore(const std::vector<std::string>& args,
                                  Store& store) {
  if (args.size() != 3) {
    return "-ERR wrong number of arguments for 'ZSCORE' command\r\n";
  }

  const std::string& key = args[1];
  const std::string& member = args[2];

  const auto result = store.zscore(key, member);

  if (const auto* score = std::get_if<std::optional<double>>(&result)) {
    if (!score->has_value()) {
      return "$-1\r\n";
    }

    char buffer[64];

    const auto [ptr, ec] =
        std::to_chars(buffer, buffer + sizeof(buffer), **score);

    if (ec != std::errc{}) {
      return "-ERR failed to format score\r\n";
    }

    return resp::encode_bulk_string(std::string(buffer, ptr));

  } else if (const auto* error = std::get_if<ZScoreError>(&result)) {
    switch (*error) {
      case ZScoreError::WRONG_TYPE:
        return "-WRONGTYPE Operation against a key holding the wrong kind of "
               "value\r\n";
    }
  }

  return "-ERR unknown ZSCORE result\r\n";
}

static std::string execute_zrem(const std::vector<std::string>& args,
                                Store& store) {
  if (args.size() != 3) {
    return "-ERR wrong number of arguments for 'ZREM' command\r\n";
  }

  const std::string& key = args[1];
  const std::string& member = args[2];

  const auto result = store.zrem(key, member);

  if (const auto* removed = std::get_if<bool>(&result)) {
    return resp::encode_integer(*removed);

  } else if (const auto* error = std::get_if<ZRemError>(&result)) {
    switch (*error) {
      case ZRemError::WRONG_TYPE:
        return "-WRONGTYPE Operation against a key holding the wrong kind of "
               "value\r\n";
    }
  }

  return "-ERR unknown ZREM result\r\n";
}

static bool is_allowed_in_subscribed_mode(const std::string& command) {
  const std::string cmd = normalize(command);

  return cmd == "SUBSCRIBE" || cmd == "UNSUBSCRIBE" || cmd == "PSUBSCRIBE" ||
         cmd == "PUNSUBSCRIBE" || cmd == "PING" || cmd == "QUIT";
}

}  // namespace miniredis