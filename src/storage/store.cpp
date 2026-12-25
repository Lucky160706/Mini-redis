#include "store.hpp"

#include <utility>
#include <variant>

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

  if (const auto* value = std::get_if<std::string>(&entry.value)) {
    return *value;
  }

  return std::nullopt;
}

std::size_t Store::rpush(const std::string& key,
                         std::span<const std::string> elements) {
  std::lock_guard lk(mutex_);

  if (!data_.contains(key)) {
    data_[key] = Entry{List{}, std::nullopt};
  }

  auto& entry = data_[key];

  if (auto* list = std::get_if<List>(&entry.value)) {
    for (const auto& element : elements) {
      list->push_back(element);
    }
    return list->size();
  }

  return 0;
}

}  // namespace miniredis