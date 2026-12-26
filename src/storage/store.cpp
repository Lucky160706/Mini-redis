#include "store.hpp"

#include <cstdint>
#include <utility>
#include <variant>
#include <vector>

namespace miniredis {

void Store::set(const std::string& key, const std::string& value,
                std::optional<std::chrono::milliseconds> ttl) {
  std::lock_guard<std::mutex> lk(mutex_);
  Entry entry{value, std::nullopt};

  if (ttl != std::nullopt) {
    entry.expires_at = Clock::now() + *ttl;
  }
  data_[key] = std::move(entry);
}

std::optional<std::string> Store::get(const std::string& key) {
  std::lock_guard lk(mutex_);

  auto it = data_.find(key);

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

  // Insert an empty list if the key is missing; otherwise,
  // keep the existing entry.
  auto [it, _] = data_.emplace(key, Entry{List{}, std::nullopt});

  auto& entry = it->second;

  if (auto* list = std::get_if<List>(&entry.value)) {
    for (const auto& element : elements) {
      list->push_back(element);
    }
    return list->size();
  }

  return 0;
}

std::size_t Store::lpush(const std::string& key,
                         std::span<const std::string> elements) {
  std::lock_guard lk(mutex_);

  // Insert an empty list if the key is missing; otherwise,
  // keep the existing entry.
  auto [it, _] = data_.emplace(key, Entry{List{}, std::nullopt});

  auto& entry = it->second;

  if (auto* list = std::get_if<List>(&entry.value)) {
    for (const auto& element : elements) {
      list->push_front(element);
    }
    return list->size();
  }

  return 0;
}

std::vector<std::string> Store::lrange(const std::string& key,
                                       std::int64_t start, std::int64_t stop) {
  std::lock_guard lk(mutex_);

  const auto it = data_.find(key);

  if (it == data_.end()) {
    return {};
  }

  const auto& entry = it->second;

  if (auto* list = std::get_if<List>(&entry.value)) {
    const std::int64_t length = static_cast<std::int64_t>(list->size());

    // Normalize negative indexes.
    if (start < 0) {
      start += length;
    }

    if (stop < 0) {
      stop += length;
    }

    // Clamp indexes to valid boundaries.
    start = std::max(std::int64_t{0}, start);
    stop = std::min(length - 1, stop);

    // Validate the normalized range.
    if (start >= length || start > stop) {
      return {};
    }

    // Convert the inclusive range to a half-open iterator range.
    return std::vector<std::string>(list->begin() + start,
                                    list->begin() + stop + 1);
  }

  return {};
}

std::size_t Store::llen(const std::string& key) {
  std::lock_guard lk(mutex_);

  // Insert an empty list if the key is missing; otherwise,
  // keep the existing entry.
  auto [it, _] = data_.emplace(key, Entry{List{}, std::nullopt});

  auto& entry = it->second;

  if (auto* list = std::get_if<List>(&entry.value)) {
    return list->size();
  }

  return 0;
}

// Removes and returns the first element or std::nullopt.
std::optional<std::string> Store::lpop(const std::string& key) {
  std::lock_guard lk(mutex_);

  auto it = data_.find(key);

  if (it == data_.end()) {
    return std::nullopt;
  }

  auto& entry = it->second;

  if (auto* list = std::get_if<List>(&entry.value)) {
    if (list->empty()) {
      return std::nullopt;
    }

    std::string first_elem = std::move(list->front());

    list->pop_front();

    return first_elem;
  }

  return std::nullopt;
}

// Removes and returns up to count elements from the front.
std::vector<std::string> Store::lpop(const std::string& key,
                                     std::size_t count) {
  std::lock_guard lk(mutex_);

  const auto it = data_.find(key);

  if (it == data_.end()) {
    return {};
  }

  auto& entry = it->second;

  if (auto* list = std::get_if<List>(&entry.value)) {
    const std::size_t num_to_remove = std::min(count, list->size());

    std::vector<std::string> removed_elements;

    removed_elements.reserve(num_to_remove);

    for (std::size_t i = 0; i < num_to_remove; ++i) {
      removed_elements.push_back(std::move(list->front()));
      list->pop_front();
    }

    return removed_elements;
  }

  return {};
}

}  // namespace miniredis