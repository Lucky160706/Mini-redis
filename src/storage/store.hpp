#ifndef STORE_HPP
#define STORE_HPP

#include <chrono>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <variant>

namespace miniredis {

// Stores key-value pairs in memory and provides thread-safe access.
class Store {
 public:
  // Inserts or overwrites a key-value pair with an optional TTL.
  //
  // Parameters:
  //   - key: The key to insert or update.
  //   - value: The value associated with the key.
  //   - ttl: Optional lifetime in milliseconds.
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

  // Retrieves a value and removes expired entries.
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

  // Appends an element to the end of a list.
  //
  // Parameters:
  //   - key: The key identifying the list.
  //   - element: The string to append.
  //
  // Requires:
  //   - The key is missing or contains a list.
  //
  // Modifies:
  //   - The underlying key-value storage.
  //
  // Ensures:
  //   - Creates a new list if the key does not exist.
  //   - Appends the element to the end of the list.
  //   - Returns the number of elements after insertion.
  //   - Performs the operation atomically.
  std::size_t rpush(const std::string& key, const std::string& element);

 private:
  using Clock = std::chrono::steady_clock;

  // Represents an ordered collection of strings.
  using List = std::deque<std::string>;

  // Represents a supported Redis value type.
  using Value = std::variant<std::string, List>;

  // Represents a stored value and its optional expiration time.
  struct Entry {
    Value value;  // The stored string value.

    std::optional<Clock::time_point>
        expires_at;  // The expiration deadline, or std::nulloopt for
                     // persistent keys.
  };

  // Maps keys to their stored values.
  std::unordered_map<std::string, Entry> data_;

  // Protects concurrent access to the underlying storage.
  mutable std::mutex mutex_;
};

}  // namespace miniredis

#endif  // MINiredis_STORE_HPP