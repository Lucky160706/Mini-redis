#include "store.hpp"

#include <utility>

namespace miniredis {

// Inserts or overwrites a key-value pair.
void Store::set(const std::string& key, const std::string& value,
                std::optional<std::chrono::milliseconds> ttl) {
  std::lock_guard<std::mutex> lk(mutex_);
  Entry entry{value, std::nullopt};

  if (ttl != std::nullopt) {
    entry.expires_at = Clock::now() + *ttl;
  }
  data_[key] = std::move(entry);
}

// Retrieves a stored value or returns std::nullopt.
std::optional<std::string> Store::get(const std::string& key) {
  std::lock_guard lk(mutex_);

  const auto it = data_.find(key);

  if (it == data_.end()) {
    return std::nullopt;
  }

  const auto& entry = it->second;

  if (entry.expires_at && Clock::now() >= *entry.expires_at) {
    data_.erase(it);
    return std::nullopt;
  }

  return entry.value;
}

}  // namespace miniredis