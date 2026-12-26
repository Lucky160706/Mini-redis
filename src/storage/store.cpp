#include "store.hpp"

#include <algorithm>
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

    const std::size_t list_length = list->size();

    serve_waiters_locked(key, *list);

    return list_length;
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

    const std::size_t list_length = list->size();

    serve_waiters_locked(key, *list);

    return list_length;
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

std::optional<std::string> Store::blpop(const std::string& key,
                                        std::chrono::duration<double> timeout) {
  std::unique_lock<std::mutex> lk(mutex_);

  auto it = data_.find(key);

  if (it != data_.end()) {
    auto& entry = it->second;
    auto* list = std::get_if<List>(&entry.value);

    if (list == nullptr) {
      return std::nullopt;
    }

    if (!list->empty()) {
      std::string first_elem = std::move(list->front());

      list->pop_front();

      if (list->empty()) {
        data_.erase(it);
      }

      return first_elem;
    }
  }

  // Register a waiter if the list is missing or empty.
  std::shared_ptr<Waiter> waiter = std::make_shared<Waiter>();

  waiters_[key].push_back(waiter);

  // Wait indefinitely if the timeout is zero.
  if (timeout == std::chrono::duration<double>::zero()) {
    waiter->cv.wait(lk, [&waiter] { return waiter->value.has_value(); });

    return std::move(waiter->value);
  }

  // Wait until an element is assigned or the timeout expires.
  const bool ready = waiter->cv.wait_for(
      lk, timeout, [&waiter] { return waiter->value.has_value(); });

  // The producer has already removed the served waiter.
  if (ready) {
    return std::move(waiter->value);
  }

  const auto queue_it = waiters_.find(key);

  if (queue_it != waiters_.end()) {
    auto& queue = queue_it->second;

    // Remove only the timed-out waiter.
    const auto waiter_it = std::find(queue.begin(), queue.end(), waiter);

    if (waiter_it != queue.end()) {
      queue.erase(waiter_it);
    }

    // Remove the waiting queue if no clients remain.
    if (queue.empty()) {
      waiters_.erase(queue_it);
    }
  }

  return std::nullopt;
}

void Store::serve_waiters_locked(const std::string& key, List& list) {
  const auto it = waiters_.find(key);

  if (it == waiters_.end()) {
    return;
  }

  auto& queue = it->second;

  while (!queue.empty() && !list.empty()) {
    auto waiter = queue.front();
    queue.pop_front();

    waiter->value = std::move(list.front());

    list.pop_front();

    waiter->cv.notify_one();
  }

  if (queue.empty()) {
    waiters_.erase(it);
  }
}

ValueType Store::type(const std::string& key) {
  std::lock_guard lk(mutex_);

  auto it = data_.find(key);

  if (it == data_.end()) {
    return ValueType::NONE;
  }

  const auto& entry = it->second;

  if (entry.expires_at && Clock::now() >= *entry.expires_at) {
    data_.erase(it);
    return ValueType::NONE;
  }

  if (std::holds_alternative<std::string>(it->second.value)) {
    return ValueType::STRING;
  } else if (std::holds_alternative<List>(it->second.value)) {
    return ValueType::LIST;
  } else if (std::holds_alternative<Stream>(it->second.value)) {
    return ValueType::STREAM;
  }

  return ValueType::NONE;
}

std::optional<std::string> Store::xadd(const std::string& key,
                                       const std::string& id,
                                       StreamFields fields) {
  std::lock_guard lk(mutex_);

  auto [it, _] = data_.emplace(key, Entry{Stream{}, std::nullopt});

  auto& entry = it->second;

  if (auto* stream = std::get_if<Stream>(&entry.value)) {
    StreamEntry stream_entry{id, fields};
    stream->push_back(std::move(stream_entry));
  }

  return id;
}

}  // namespace miniredis
