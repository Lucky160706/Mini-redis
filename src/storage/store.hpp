#ifndef STORE_HPP
#define STORE_HPP

#include <chrono>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>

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

 private:
  using Clock = std::chrono::steady_clock;

  // Represents a stored value and its optional expiration time.
  struct Entry {
    // The stored string value.
    std::string value;

    // The expiration deadline, or std::nulloopt for persistent keys.
    std::optional<Clock::time_point> expires_at;
  };

  // Maps keys to their stored values.
  std::unordered_map<std::string, Entry> data_;

  // Protects concurrent access to the underlying storage.
  mutable std::mutex mutex_;
};

}  // namespace miniredis

#endif  // MINiredis_STORE_HPP