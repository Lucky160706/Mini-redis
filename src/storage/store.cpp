#include "store.hpp"

namespace miniredis {

// Inserts or overwrites a key-value pair.
void Store::set(const std::string& key, const std::string& value) {
  std::lock_guard<std::mutex> lk(mutex_);
  data_[key] = value;
}

// Retrieves a stored value or returns std::nullopt.
std::optional<std::string> Store::get(const std::string& key) const {
  std::lock_guard lk(mutex_);

  const auto it = data_.find(key);
  if (it == data_.end()) {
    return std::nullopt;
  }

  return it->second;
}

}  // namespace miniredis