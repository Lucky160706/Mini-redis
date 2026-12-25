#ifndef STORE_HPP
#define STORE_HPP

#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>

namespace miniredis {

// Stores key-value pairs in memory and provides thread-safe access.
class Store {
 public:
  // Inserts or updates a key-value pair.
  //
  // Parameters:
  //   - key: The key to insert or update.
  //   - value: The value associated with the key.
  //
  // Requires:
  //   - Nothing.
  //
  // Modifies:
  //   - The underlying key-value storage.
  //
  // Ensures:
  //   - Associates key with value.
  //   - Overwrites the previous value if the key exists.
  //   - Performs the operation atomically.
  void set(const std::string& key, const std::string& value);

  // Retrieves the value associated with a key.
  //
  // Parameters:
  //   - key: The key to look up.
  //
  // Requires:
  //   - Nothing.
  //
  // Modifies:
  //   - No stored key-value pairs.
  //
  // Ensures:
  //   - Returns a copy of the associated value if found.
  //   - Returns std::nullopt if the key does not exist.
  //   - Performs the lookup atomically.
  std::optional<std::string> get(const std::string& key) const;

 private:
  // Maps keys to their stored values.
  std::unordered_map<std::string, std::string> data_;

  // Protects concurrent access to the underlying storage.
  mutable std::mutex mutex_;
};

}  // namespace miniredis

#endif  // MINiredis_STORE_HPP