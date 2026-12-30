#ifndef STORE_HPP
#define STORE_HPP

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <variant>

#include "sorted_set.hpp"

namespace miniredis {

// Represents the supported types of stored values.
enum class ValueType { NONE, STRING, LIST, STREAM };

enum class XAddError { WRONG_TYPE, INVALID_ID, ZERO_ID, ID_NOT_INCREASING };

// Represents a stream query error.
enum class XRangeError { WRONG_TYPE, INVALID_ID };

// Represents possible errors during a stream read.
enum class XReadError { WRONG_TYPE, INVALID_ID };

enum class IncrError { WRONG_TYPE, INVALID_INTEGER, INTEGER_OVERFLOW };

enum class ZAddError { WRONG_TYPE, INVALID_SCORE };

enum class ZRankError { WRONG_TYPE };

enum class ZRangeError { WRONG_TYPE };

enum class ZCardError { WRONG_TYPE };

enum class ZScoreError { WRONG_TYPE };

enum class ZRemError { WRONG_TYPE };

using ZAddResult = std::variant<bool, ZAddError>;

using ZRankResult = std::variant<std::optional<std::size_t>, ZRankError>;

using ZRangeResult = std::variant<std::vector<std::string>, ZRangeError>;

using ZCardResult = std::variant<std::size_t, ZCardError>;

using ZScoreResult = std::variant<std::optional<double>, ZScoreError>;

using ZRemResult = std::variant<bool, ZRemError>;

// Represents the incremented value or an increment error.
using IncrResult = std::variant<std::int64_t, IncrError>;

using Clock = std::chrono::steady_clock;

// Represents an ordered sequence of field-value pairs.
using StreamFields = std::vector<std::pair<std::string, std::string>>;

// Represents a numeric stream entry ID.
struct StreamId {
  std::uint64_t milliseconds;
  std::uint64_t sequence;
};

// Represents a requested stream ID with an optional numeric components.
struct StreamIdSpec {
  std::optional<std::uint64_t> milliseconds;
  std::optional<std::uint64_t> sequence;
};

// Represents one entry in a stream.
struct StreamEntry {
  StreamId id;
  StreamFields fields;
};

// Stores stream entries in insertion order.
using Stream = std::vector<StreamEntry>;

// Represents matching entries from a named stream.
struct StreamReadResult {
  std::string key;
  Stream entries;
};

// Represents an ordered collection of strings.
using List = std::deque<std::string>;

// Represents a supported Redis value type.
using Value = std::variant<std::string, List, Stream, SortedSet>;

// Represents the inserted stream ID or an XADD error.
using XAddResult = std::variant<std::string, XAddError>;

// Represents the result of a stream range query.
using XRangeResult = std::variant<Stream, XRangeError>;

// Represents matching stream entries or a stream read error.
using XReadResult = std::variant<Stream, XReadError>;

// Represents results from multiple streams or a read error.
using XReadMultiResult =
    std::variant<std::vector<StreamReadResult>, XReadError>;

using ResolveIdResult = std::variant<StreamId, XAddError>;

// Stores key-value pairs in memory and provides thread-safe access.
class Store {
 public:
  // Inserts or overwrites a key-value pair with an optional TTL.
  //
  // Parameters:
  //   - key: The key to insert or update.
  //   - value: The value associated with the key.
  //   - ttl: Optional lifetime in illiseconds.
  //
  // Requires:
  //   - ttl is positive if provided.
  //
  // Modifies:
  //   - The underlying key-value storage.
  //
  // Ensures:
  //   - Associates key with value.
  //   - Sets an expiration deadline if ttl is provided.
  //   - Removes any previous expiration if ttl is omitted.
  //   - Performs the operation atomically.
  void set(const std::string& key, const std::string& value,
           std::optional<std::chrono::milliseconds> ttl = std::nullopt);

  // Appends elements to the list and returns its length before
  // serving waiters.
  //
  // Parameters:
  //   - key: The key to look up.
  //
  // Requires:
  //   - Nothing.
  //
  // Modifies:
  //   - May remove an expired entry.
  //
  // Ensures:
  //   - Returns the stored value if the key exists and is valid.
  //   - Returns std::nullopt if the key is missing or expired.
  //   - Removes the entry if it has expired.
  //   - Performs the operation atomically.
  std::optional<std::string> get(const std::string& key);

  // Appends one or more elements to the end of a list and returns
  // its length before serving waiters.
  //
  // Parameters:
  //   - key: The key identifying the list.
  //   - elements: The elements to append in order.
  //
  // Requires:
  //   - elements is not empty.
  //   - The key is missing or contains a list.
  //
  // Modifies:
  //   - The underlying key-value storage.
  //
  // Ensures:
  //   - Creates a new list if the key does not exist.
  //   - Appends all elements in their original order.
  //   - Returns the list length after insertion.
  //   - Performs the operation atomically.
  std::size_t rpush(const std::string& key,
                    std::span<const std::string> elements);

  // Prepends elements to a list, creating it if necessary.
  //
  // Parameters:
  //   - key: The list's key.
  //   - elements: The elements to prepend.
  //
  // Requires:
  //   - elements is not empty.
  //   - The key is absent or associated with a list.
  //
  // Modifies:
  //   - The list associated with key.
  //
  // Ensures:
  //   - Elements are prepended in argument order.
  //   - Existing elements retain their relative order.
  //   - Returns the updated list length.
  std::size_t lpush(const std::string& key,
                    std::span<const std::string> elements);

  // Retrieves a range of elements from a list.
  //
  // Parameters:
  //   - key: The key identifying the list.
  //   - start: The inclusive starting index.
  //   - stop: The inclusive ending index.
  //
  // Requires:
  //   - The key is missing or contains a list.
  //
  // Modifies:
  //   - Nothing.
  //
  // Ensures:
  //   - Supports both positive and negative indexes.
  //   - Negative indexes are relative to the end of the list.
  //   - Clamps start to 0 if it falls before the first element.
  //   - Clamps stop to the last index if it exceeds the list length.
  //   - Returns an empty vector if the key does not exist.
  //   - Returns an empty vector if the normalized range is invalid.
  //   - Returns a copy of the requested elements in their original order.
  std::vector<std::string> lrange(const std::string& key, std::int64_t start,
                                  std::int64_t stop);

  // Retrieves the number of elements in a list.
  //
  // Parameters:
  //   - key: The key identifying the list.
  //
  // Requires:
  //   - The key is missing or contains a list.
  //
  // Modifies:
  //   - Nothing.
  //
  // Ensures:
  //   - Returns the number of elements in the list.
  //   - Returns 0 if the key does not exist.
  std::size_t llen(const std::string& key);

  // Removes and returns the first element of a list.
  //
  // Parameters:
  //   - key: The key identifying the list.
  //
  // Requires:
  //   - The key is missing or contains a list.
  //
  // Modifies:
  //   - The list associated with key, if non-empty.
  //
  // Ensures:
  //   - Removes and returns the first element of the list.
  //   - Preserves the relative order of remaining elements.
  //   - Returns std::nullopt if the list is missing or empty.
  std::optional<std::string> lpop(const std::string& key);

  // Removes and returns up to count elements from the front of a list.
  //
  // Parameters:
  //   - key: The key identifying the list.
  //   - count: The maximum number of elements to remove.
  //
  // Requires:
  //   - The key is missing or contains a list.
  //
  // Modifies:
  //   - The list associated with key, if non-empty.
  //
  // Ensures:
  //   - Removes at most count elements from the front.
  //   - Returns the removed elements in their original order.
  //   - Preserves the relative order of remaining elements.
  //   - Returns all elements if count exceeds the list length.
  //   - Returns an empty vector if the list is missing, empty,
  //     or count is zero.
  std::vector<std::string> lpop(const std::string& key, std::size_t count);

  // Blocks until a list element becomes available or the timeout expires.
  //
  // Parameters:
  //   - key: The key identifying the list.
  //   - timeout: The maximum waiting duration in seconds.
  //
  // Requires:
  //   - timeout is finite, non-negative, and representable
  //     by the waiting clock.
  //   - The key is missing or contains a list.
  //
  // Modifies:
  //   - The list and waiting queue associated with key.
  //
  // Ensures:
  //   - Removes and returns the first element if available.
  //   - Waits indefinitely if timeout is zero.
  //   - Returns std::nullopt if the timeout expires.
  //   - Removes the waiter from the queue upon timeout.
  std::optional<std::string> blpop(const std::string& key,
                                   std::chrono::duration<double> timeout =
                                       std::chrono::duration<double>::zero());

  // Distributes available list elements to waiting clients.
  //
  // Parameters:
  //   - key: The key identifying the list.
  //   - list: The list containing available elements.
  //
  // Requires:
  //   - The caller holds mutex_.
  //   - list is associated with key.
  //
  // Modifies:
  //   - list.
  //   - The waiting queue associated with key.
  //
  // Ensures:
  //   - Serves waiting clients in FIFO order.
  //   - Removes one element for each served client.
  //   - Notifies each served client.
  //   - Removes the waiting queue if it becomes empty.
  void serve_waiters_locked(const std::string& key, List& list);

  // Identifies the type of value stored at a given key.
  //
  // Parameters:
  //   - key: The key to inspect.
  //
  // Requires:
  //   - Nothing.
  //
  // Modifies:
  //   - Removes the entry if it has expired.
  //
  // Ensures:
  //   - Returns ValueType::NONE for missing or expired keys.
  //   - Returns the corresponding type for an existing value.
  ValueType type(const std::string& key);

  // Validates and appends an entry to a stream.
  //
  // Parameters:
  //   - key: The key identifying the stream.
  //   - id: The explicit stream entry ID.
  //   - fields: The ordered field-value pairs.
  //
  // Requires:
  //   - fields is non-empty.
  //
  // Modifies:
  //   - The stream associated with key on successful insertion.
  //   - May remove an expired entry.
  //
  // Ensures:
  //   - Accepts only valid IDs strictly greater than 0-0.
  //   - Requires new IDs to be greater than the last stream ID.
  //   - Creates a stream if the key is missing or expired.
  //   - Preserves existing entries and field order.
  //   - Returns the inserted ID on success.
  //   - Returns the corresponding XAddError on failure.
  //   - Does not create a stream or append an entry on failure.
  XAddResult xadd(const std::string& key, const std::string& id,
                  StreamFields fields);

  // Retrieves stream entries within an inclusive ID range.
  //
  // Parameters:
  //   - key: The key identifying the stream.
  //   - start: The inclusive starting ID.
  //   - end: The inclusive ending ID.
  //
  // Ensures:
  //   - Returns matching entries in increasing ID order.
  //   - Returns an empty result for missing keys or empty ranges.
  //   - Returns INVALID_ID for malformed boundary IDs.
  //   - Returns WRONG_TYPE if the key contains another value type.
  //   - Does not remove or modify stored stream entries.
  XRangeResult xrange(const std::string& key, std::string_view start,
                      std::string_view end);

  // Reads entries with IDs strictly greater than the requested IDs.
  //
  // Parameters:
  //   - keys: The stream keys to read.
  //   - ids: The exclusive lower ID boundaries, one per key.
  //          Missing sequence numbers default to 0.
  //
  // Requires:
  //   - keys and ids must be non-empty and have the same size.
  //
  // Ensures:
  //   - Returns matching entries grouped by key, in request order.
  //   - Returns entries within each stream in increasing ID order.
  //   - Skips missing, expired, or non-matching streams.
  //   - Returns an empty vector if no entries match.
  //   - Returns XReadError::INVALID_ID for invalid IDs.
  //   - Returns XReadError::WRONG_TYPE for existing, unexpired non-stream
  //   values.
  //   - Returns copies without modifying stored stream entries.
  //   - May remove expired keys.
  //
  // Thread Safety:
  //   - Holds mutex_ throughout the entire read operation.
  //   - Prevents concurrent modifications while reading.
  XReadMultiResult xread(const std::vector<std::string>& keys,
                         const std::vector<std::string>& ids,
                         std::optional<std::chrono::milliseconds> timeout);

  // Increments the integer value stored at the given key by one.
  //
  // Parameters:
  //   - key: The key whose value will be incremented.
  //
  // Ensures:
  //   - Returns the incremented integer on success.
  //   - Stores the updated value as a string.
  //   - Preserves the existing expiration time.
  //   - Returns IncrError if the operation fails.
  //   - Performs the read-modify-write operation atomically.
  IncrResult incr(const std::string& key);

  // Returns the current modification version of the given key.
  //
  // Parameters:
  //   - key: The key whose modification version will be retrieved.
  //
  // Requires:
  //   - The caller must not already hold mutex_.
  //
  // Ensures:
  //   - Returns the recorded modification version if one exists.
  //   - Returns 0 if the key has no recorded modification history.
  //   - Does not create a new version entry.
  //   - Does not modify the stored value or its modification version.
  //   - Performs the version lookup in a thread-safe manner.
  std::uint64_t get_key_version(const std::string& key);

  // Retrieves all non-expired keys in the store.
  //
  // Ensures:
  //   - Returns all existing, non-expired keys.
  //   - Includes keys of every supported value type.
  //   - Returns an empty vector if no live keys exist.
  //   - Does not guarantee any particular key order.
  //   - Provides thread-safe access to the storage.
  std::vector<std::string> keys();

  // Inserts or updates a member in a sorted set.
  //
  // Parameters:
  //   - key: The sorted set's storage key.
  //   - member: The unique member identifier.
  //   - score: The member's numerical score.
  //
  // Returns:
  //   - true: A new member was inserted.
  //   - false: An existing member was updated or unchanged.
  //   - std::nullopt: The key contains an incompatible data type.
  ZAddResult zadd(const std::string& key, const std::string& member,
                  const std::string& score);

  // Returns a member's rank, an empty result, or a type error.
  //
  // Parameters:
  //   - key: The sorted set key.
  //   - member: The member whose rank is requested.
  //
  // Ensures:
  //   - Returns the zero-based rank if the member exists.
  //   - Returns std::monostate if the key or member is absent.
  //   - Returns ZRankError::WRONG_TYPE for incompatible values.
  //   - Does not modify the sorted set.
  ZRankResult zrank(const std::string& key, const std::string& member);

  // Returns sorted-set members within an inclusive index range.
  //
  // Parameters:
  //   - key: The sorted set key.
  //   - start: Zero-based starting index.
  //   - stop: Inclusive ending index.
  //
  // Ensures:
  //   - Returns members in sorted order.
  //   - Returns an empty vector if the key or range is empty.
  //   - Returns ZRangeError::WRONG_TYPE for incompatible values.
  //   - Does not modify the sorted set.
  ZRangeResult zrange(const std::string& key, std::int64_t start,
                      std::int64_t stop);

  // Returns the cardinality of a sorted set or a type error.
  //
  // Parameters:
  //   - key: Name of the sorted set.
  //
  // Ensures:
  //   - Returns the number of members if the sorted set exists.
  //   - Returns zero if the key does not exist.
  //   - Returns WRONG_TYPE if the key holds another data type.
  //   - Does not modify storage.
  ZCardResult zcard(const std::string& key);

  // Returns a member's score, an empty result, or a type error.
  //
  // Parameters:
  //   - key: Name of the sorted set.
  //   - member: Name of the member.
  //
  // Ensures:
  //   - Returns the current score if both key and member exist.
  //   - Returns std::monostate if either is missing.
  //   - Returns WRONG_TYPE if the key holds another data type.
  //   - Does not modify storage.
  ZScoreResult zscore(const std::string& key, const std::string& member);

  // Removes a member from a stored sorted set.
  //
  // Parameters:
  //   - key: The sorted set key.
  //   - member: The member to remove.
  //
  // Ensures:
  //   - Returns true if the member is removed.
  //   - Returns false if the key or member does not exist.
  //   - Returns WRONG_TYPE if the key is not a sorted set.
  //   - Deletes the key if its last member is removed.
  //   - Updates the key version upon successful removal.
  ZRemResult zrem(const std::string& key, const std::string& member);

 private:
  // Retrieves stream entries with IDs strictly greater than the given ID.
  //
  // Parameters:
  //   - key: The key of the stream to read.
  //   - id: The exclusive lower ID boundary.
  //
  // Requires:
  //   - The caller must hold mutex_.
  //
  // Ensures:
  //   - Returns copies of matching entries in increasing ID order.
  //   - Returns an empty Stream if the key does not exist or no entries match.
  //   - Returns XReadError::WRONG_TYPE if the key contains a non-stream value.
  //   - Does not modify stored stream entries.
  //   - Does not acquire or release mutex_.
  XReadResult xread_locked(const std::string& key, const StreamId& id);

  // Advances the modification version of the given key.
  //
  // Parameters:
  //   - key: The key whose modification version will be incremented.
  //
  // Requires:
  //   - The caller must already hold mutex_.
  //   - The key has been successfully modified.
  //
  // Ensures:
  //   - Increments the existing modification version by one.
  //   - Initializes the version to 1 if no modification history exists.
  //   - Does not modify the actual stored value.
  //   - Does not acquire or release mutex_.
  void mark_modified_locked(const std::string& key);

  // Represents a stored value and its optional expiration time.
  struct Entry {
    Value value;  // The stored string value.

    std::optional<Clock::time_point>
        expires_at;  // The expiration deadline, or std::nulloopt for
                     // persistent keys.
  };

  // Represents a client waiting for a list element
  struct Waiter {
    std::condition_variable
        cv;  // Allow this specific client to block and wake up
    std::optional<std::string>
        value;  // Stores the element assigned to the waiting client.
  };

  std::unordered_map<std::string, Entry>
      data_;  // Maps keys to their stored values.

  mutable std::mutex
      mutex_;  // Protects concurrent access to the underlying storage.

  std::unordered_map<std::string, std::deque<std::shared_ptr<Waiter>>>
      waiters_;  // Maps each list key to its FIFO queue of waiting clients.

  // Notifies waiting readers when new stream entries are added.
  std::condition_variable stream_cv_;

  // Tracks modification versions for keys
  std::unordered_map<std::string, std::uint64_t> key_versions_;
};

}  // namespace miniredis

#endif  // MINiredis_STORE_HPP