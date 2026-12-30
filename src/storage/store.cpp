#include "store.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>
#include <variant>
#include <vector>

namespace miniredis {
// ============================================================
// Stream ID Helpers
// ============================================================

// Parses an explicit stream ID into its numeric components.
//
// Parameters:
//   - id: A string in the format "milliseconds-sequence".
//
// Requires:
//   - The underlying character sequence remains valid during the call.
//
// Ensures:
//   - Accepts exactly two unsigned decimal integers separated by '-'.
//   - Returns a StreamId containing both numeric components.
//   - Returns std::nullopt for malformed or overflowing components.
//   - Does not validate the ID against existing stream entries.
//   - Accepts "0-0" as a syntactically valid ID.
static std::optional<StreamId> parse_stream_id(std::string_view id);

// Parses an explicit, partially automatic, or fully automatic stream ID.
//
// Ensures:
//   - Accepts "milliseconds-sequence", "milliseconds-*", and "*".
//   - Returns numeric components for an explicit ID.
//   - Returns std::nullopt in the sequence field for "milliseconds-*".
//   - Returns std::nullopt in both fields for "*".
//   - Returns std::nullopt as the function result for malformed IDs
//     or numeric components that overflow std::uint64_t.
static std::optional<StreamIdSpec> parse_stream_id_spec(std::string_view id);

// Formats a numeric stream ID as a string.
//
// Parameters:
//   - id: The numeric stream ID.
//
// Ensures:
//   - Returns the ID in the format "milliseconds-sequence".
//   - Preserves the numeric values of both components.
static std::string format_stream_id(const StreamId& id);

// Compares two stream IDs numerically.
//
// Parameters:
//   - lhs: The first ID.
//   - rhs: The second ID.
//
// Ensures:
//   - Compares milliseconds before sequence numbers.
//   - Returns true if lhs is strictly smaller than rhs.
//   - Returns false if the IDs are equal.
static bool is_stream_id_less(const StreamId& lhs, const StreamId& rhs);

// Resolves a requested ID using the latest stream entry.
//
// Parameters:
//   - spec: The requested stream ID.
//   - last_id: The latest stored ID, or nullptr if the stream is empty.
//
// Ensures:
//   - Preserves explicitly provided values.
//   - Generates missing timestamp and sequence values.
//   - Returns an ID greater than 0-0 and last_id (if present).
//   - Returns an XAddError if resolution fails.
static ResolveIdResult resolve_stream_id(const StreamIdSpec& spec,
                                         const StreamId* last_id);

// Parses a stream ID used as an inclusive range boundary.
//
// Parameters:
//   - id: The range ID to parse. Supported formats are:
//       "milliseconds-sequence": A complete stream ID.
//       "milliseconds": A stream ID with an omitted sequence.
//       "-": The minimum possible stream ID.
//       "+": The maximum possible stream ID.
//   - default_sequence: The sequence number to use when omitted.
//
// Ensures:
//   - Returns the parsed StreamId for a valid ID.
//   - Returns {0, 0} if id is "-".
//   - Returns {UINT64_MAX, UINT64_MAX} if id is "+".
//   - Uses default_sequence only when the sequence is omitted.
//   - Returns std::nullopt if the ID is malformed or out of range.
static std::optional<StreamId> parse_range_id(std::string_view id,
                                              std::uint64_t default_sequence);

// Returns the current Unix time in milliseconds.
//
// Requires:
//   - The system clock is at or after the Unix epoch.
//
// Ensures:
//   - Returns the number of milliseconds since the Unix epoch.
static std::uint64_t current_unix_time_ms();

// ============================================================
// String Operations
// ============================================================

// Stores a string value with an optional expiration time.
void Store::set(const std::string& key, const std::string& value,
                std::optional<std::chrono::milliseconds> ttl) {
  std::lock_guard<std::mutex> lk(mutex_);
  Entry entry{value, std::nullopt};

  if (ttl != std::nullopt) {
    entry.expires_at = Clock::now() + *ttl;
  }
  data_[key] = std::move(entry);

  // Record the modification for WATCH conflict detection.
  ++key_versions_[key];
}

// Retrieves a string value or std::nullopt if unavailable.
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

IncrResult Store::incr(const std::string& key) {
  std::lock_guard lk(mutex_);
  const auto it = data_.find(key);

  if (it == data_.end()) {
    data_[key].value = std::to_string(1);
    return std::int64_t{1};
  }

  auto& entry = it->second;

  if (entry.expires_at && Clock::now() >= *entry.expires_at) {
    entry.value = std::to_string(1);
    entry.expires_at.reset();
    return std::int64_t{1};
  }

  if (auto* value = std::get_if<std::string>(&entry.value)) {
    std::int64_t number = 0;

    auto [ptr, ec] =
        std::from_chars(value->data(), value->data() + value->size(), number);

    if (ec != std::errc{} || ptr != value->data() + value->size()) {
      return IncrError::INVALID_INTEGER;
    }

    if (number == std::numeric_limits<std::int64_t>::max()) {
      return IncrError::INTEGER_OVERFLOW;
    }

    number++;

    *value = std::to_string(number);

    return number;
  }

  return IncrError::WRONG_TYPE;
}

// ============================================================
// List Operations
// ============================================================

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

XAddResult Store::xadd(const std::string& key, const std::string& id,
                       StreamFields fields) {
  const auto spec = parse_stream_id_spec(id);

  if (!spec.has_value()) {
    return XAddError::INVALID_ID;
  }

  std::lock_guard lk(mutex_);

  auto [it, inserted] = data_.emplace(key, Entry{Stream{}, std::nullopt});

  auto& entry = it->second;

  auto* stream = std::get_if<Stream>(&entry.value);

  if (stream == nullptr) {
    return XAddError::WRONG_TYPE;
  }

  // Ensure the new ID is strictly greater than the last ID.
  const StreamId* last_id = stream->empty() ? nullptr : &stream->back().id;

  const auto result = resolve_stream_id(*spec, last_id);

  if (const auto* error = std::get_if<XAddError>(&result)) {
    if (inserted) {
      data_.erase(it);
    }

    return *error;
  }

  const StreamId& resolved_id = std::get<StreamId>(result);

  StreamEntry stream_entry{resolved_id, std::move(fields)};

  stream->push_back(std::move(stream_entry));

  stream_cv_.notify_all();

  return format_stream_id(resolved_id);
}

XRangeResult Store::xrange(const std::string& key, std::string_view start,
                           std::string_view end) {
  std::lock_guard lk(mutex_);

  const auto it = data_.find(key);

  if (it == data_.end()) {
    return Stream{};
  }

  const auto& entry = it->second;

  if (entry.expires_at && Clock::now() >= *entry.expires_at) {
    data_.erase(it);
    return Stream{};
  }

  if (const auto* stream = std::get_if<Stream>(&entry.value)) {
    const auto parsed_start = parse_range_id(start, 0);

    const auto parsed_end =
        parse_range_id(end, std::numeric_limits<std::uint64_t>::max());

    if (!parsed_start.has_value() || !parsed_end.has_value()) {
      return XRangeError::INVALID_ID;
    }

    auto first =
        std::lower_bound(stream->begin(), stream->end(), *parsed_start,
                         [](const StreamEntry& entry, const StreamId& id) {
                           return is_stream_id_less(entry.id, id);
                         });

    auto last =
        std::upper_bound(stream->begin(), stream->end(), *parsed_end,
                         [](const StreamId& id, const StreamEntry& entry) {
                           return is_stream_id_less(id, entry.id);
                         });

    if (first > last) {
      return Stream{};
    }

    return Stream(first, last);
  }

  return XRangeError::WRONG_TYPE;
}

XReadMultiResult Store::xread(
    const std::vector<std::string>& keys, const std::vector<std::string>& ids,
    std::optional<std::chrono::milliseconds> timeout) {
  std::vector<StreamId> parsed_ids;
  parsed_ids.reserve(ids.size());

  std::vector<StreamReadResult> results;
  results.reserve(keys.size());

  std::unique_lock lk(mutex_);

  // Resolves all requested IDs while holding mutex_.
  auto resolve_ids = [&]() -> std::optional<XReadError> {
    for (std::size_t i = 0; i < ids.size(); ++i) {
      if (ids[i] == "$") {
        auto it = data_.find(keys[i]);

        if (it == data_.end()) {
          parsed_ids.push_back(StreamId{0, 0});
          continue;
        }

        if (const auto* stream = std::get_if<Stream>(&it->second.value)) {
          if (stream->empty()) {
            parsed_ids.push_back(StreamId{0, 0});

          } else {
            parsed_ids.push_back(stream->back().id);
          }
        } else {
          return XReadError::WRONG_TYPE;
        }

        continue;
      }
      const auto parsed_id = parse_range_id(ids[i], 0);

      if (!parsed_id.has_value()) {
        return XReadError::INVALID_ID;
      }

      parsed_ids.push_back(*parsed_id);
    }

    return std::nullopt;
  };

  // Resolve IDs once before reading or waiting.
  if (const auto error = resolve_ids()) {
    return *error;
  }

  std::optional<XReadError> read_error;

  auto has_matching_entries = [&]() -> bool {
    for (std::size_t i = 0; i < keys.size(); ++i) {
      auto result = xread_locked(keys[i], parsed_ids[i]);

      if (const auto* error = std::get_if<XReadError>(&result)) {
        read_error = *error;
        return true;
      }

      auto& entries = std::get<Stream>(result);

      if (entries.empty()) {
        continue;
      }

      results.emplace_back(StreamReadResult{keys[i], std::move(entries)});
    }

    return !results.empty();
  };

  if (timeout == std::nullopt) {
    has_matching_entries();
  } else if (timeout == std::chrono::milliseconds::zero()) {
    // Wait indefinitely if the timeout is zero.

    stream_cv_.wait(lk, has_matching_entries);
  } else {
    stream_cv_.wait_for(lk, *timeout, has_matching_entries);
  }

  if (read_error.has_value()) {
    return *read_error;
  }

  return results;
}

XReadResult Store::xread_locked(const std::string& key, const StreamId& id) {
  const auto it = data_.find(key);

  if (it == data_.end()) {
    return Stream{};
  }

  const auto& entry = it->second;

  if (entry.expires_at && Clock::now() >= *entry.expires_at) {
    data_.erase(it);
    return Stream{};
  }

  if (const auto* stream = std::get_if<Stream>(&entry.value)) {
    auto start =
        std::upper_bound(stream->begin(), stream->end(), id,
                         [](const StreamId& id, const StreamEntry& entry) {
                           return is_stream_id_less(id, entry.id);
                         });

    return Stream(start, stream->end());
  }

  return XReadError::WRONG_TYPE;
}

void Store::mark_modified_locked(const std::string& key) {
  ++key_versions_[key];
}

std::uint64_t Store::get_key_version(const std::string& key) {
  std::lock_guard lk(mutex_);

  const auto it = key_versions_.find(key);

  if (it == key_versions_.end()) {
    return std::uint64_t{0};
  }

  return it->second;
}

std::vector<std::string> Store::keys() {
  std::lock_guard lk(mutex_);

  auto now = Clock::now();

  std::vector<std::string> keys;

  keys.reserve(data_.size());

  for (const auto& [key, entry] : data_) {
    if (!entry.expires_at || *entry.expires_at > now) {
      keys.push_back(key);
    }
  }

  return keys;
}

ZAddResult Store::zadd(const std::string& key, const std::string& member,
                       const std::string& score) {
  double parsed_score;

  const auto [ptr, ec] =
      std::from_chars(score.data(), score.data() + score.size(), parsed_score);

  if (ec != std::errc{} || ptr != score.data() + score.size() ||
      std::isnan(parsed_score)) {
    return ZAddError::INVALID_SCORE;
  }

  std::lock_guard lk(mutex_);
  auto it = data_.find(key);

  if (it == data_.end()) {
    it = data_.emplace(key, Entry{SortedSet{}, std::nullopt}).first;
  }

  auto* sorted_set = std::get_if<SortedSet>(&it->second.value);

  if (!sorted_set) {
    return ZAddError::WRONG_TYPE;
  }

  const bool inserted = sorted_set->add(member, parsed_score);

  mark_modified_locked(key);

  return inserted;
}

ZRankResult Store::zrank(const std::string& key, const std::string& member) {
  std::lock_guard lk(mutex_);

  const auto it = data_.find(key);

  if (it == data_.end()) {
    return std::nullopt;
  }

  const auto* sorted_set = std::get_if<SortedSet>(&it->second.value);

  if (!sorted_set) {
    return ZRankError::WRONG_TYPE;
  }

  const auto rank = sorted_set->zrank(member);

  if (!rank.has_value()) {
    return std::nullopt;
  }

  return *rank;
}

ZRangeResult Store::zrange(const std::string& key, std::int64_t start,
                           std::int64_t stop) {
  std::lock_guard lk(mutex_);

  const auto it = data_.find(key);

  if (it == data_.end()) {
    return std::vector<std::string>{};
  }

  const auto* sorted_set = std::get_if<SortedSet>(&it->second.value);

  if (!sorted_set) {
    return ZRangeError::WRONG_TYPE;
  }

  return sorted_set->zrange(start, stop);
}

ZCardResult Store::zcard(const std::string& key) {
  std::lock_guard lk(mutex_);

  const auto it = data_.find(key);

  if (it == data_.end()) {
    return std::size_t{0};
  }

  const auto* sorted_set = std::get_if<SortedSet>(&it->second.value);

  if (!sorted_set) {
    return ZCardError::WRONG_TYPE;
  }

  return sorted_set->size();
}

ZScoreResult Store::zscore(const std::string& key, const std::string& member) {
  std::lock_guard lk(mutex_);

  const auto it = data_.find(key);

  if (it == data_.end()) {
    return std::nullopt;
  }

  const auto* sorted_set = std::get_if<SortedSet>(&it->second.value);

  if (!sorted_set) {
    return ZScoreError::WRONG_TYPE;
  }

  return sorted_set->score(member);
}

ZRemResult Store::zrem(const std::string& key, const std::string& member) {
  std::lock_guard lk(mutex_);

  const auto it = data_.find(key);

  if (it == data_.end()) {
    return false;
  }

  auto* sorted_set = std::get_if<SortedSet>(&it->second.value);

  if (!sorted_set) {
    return ZRemError::WRONG_TYPE;
  }

  return sorted_set->remove(member);
}

static std::optional<StreamId> parse_stream_id(std::string_view id) {
  std::size_t dash_pos = id.find('-');

  if (dash_pos == std::string_view::npos) {
    return std::nullopt;
  }

  std::string_view milliseconds_str = id.substr(0, dash_pos);

  std::string_view sequence_str = id.substr(dash_pos + 1);

  std::uint64_t milliseconds = 0;
  std::uint64_t sequence = 0;

  auto [ms_ptr, ms_ec] = std::from_chars(
      milliseconds_str.data(),
      milliseconds_str.data() + milliseconds_str.size(), milliseconds);

  auto [seq_ptr, seq_ec] = std::from_chars(
      sequence_str.data(), sequence_str.data() + sequence_str.size(), sequence);

  // Ensure both components are fully parsed as valid integers.
  if (ms_ec != std::errc{} ||
      ms_ptr != milliseconds_str.data() + milliseconds_str.size() ||
      seq_ec != std::errc{} ||
      seq_ptr != sequence_str.data() + sequence_str.size()) {
    return std::nullopt;
  }

  return StreamId{milliseconds, sequence};
}

static std::optional<StreamIdSpec> parse_stream_id_spec(std::string_view id) {
  // Handle fully automatic IDs.
  if (id == "*") {
    return StreamIdSpec{std::nullopt, std::nullopt};
  }

  const std::size_t dash_pos = id.find('-');

  if (dash_pos == std::string_view::npos) {
    return std::nullopt;
  }

  const std::string_view milliseconds_str = id.substr(0, dash_pos);

  const std::string_view sequence_str = id.substr(dash_pos + 1);

  // Parse an explicit ID.
  if (sequence_str != "*") {
    const auto parsed_id = parse_stream_id(id);

    if (!parsed_id.has_value()) {
      return std::nullopt;
    }

    return StreamIdSpec{parsed_id->milliseconds, parsed_id->sequence};
  }

  // Parse the timestamp for "milliseconds-*".
  std::uint64_t milliseconds = 0;

  const auto [ptr, ec] = std::from_chars(
      milliseconds_str.data(),
      milliseconds_str.data() + milliseconds_str.size(), milliseconds);

  // Reject invalid or overflowing timestamps.
  if (ec != std::errc{} ||
      ptr != milliseconds_str.data() + milliseconds_str.size()) {
    return std::nullopt;
  }

  return StreamIdSpec{milliseconds, std::nullopt};
}

static std::string format_stream_id(const StreamId& id) {
  return std::to_string(id.milliseconds) + "-" + std::to_string(id.sequence);
}

static bool is_stream_id_less(const StreamId& lhs, const StreamId& rhs) {
  if (lhs.milliseconds == rhs.milliseconds) {
    return lhs.sequence < rhs.sequence;
  }
  return lhs.milliseconds < rhs.milliseconds;
}

static ResolveIdResult resolve_stream_id(const StreamIdSpec& spec,
                                         const StreamId* last_id) {
  std::uint64_t sequence = 0;

  std::uint64_t milliseconds = 0;

  if (spec.milliseconds.has_value()) {
    milliseconds = *spec.milliseconds;
  } else {
    milliseconds = current_unix_time_ms();

    // Prevent the timestamp from going backward.
    if (last_id != nullptr) {
      milliseconds = std::max(milliseconds, last_id->milliseconds);
    }
  }

  if (spec.sequence.has_value()) {
    // Preserve an explicitly supplied sequence number.
    sequence = *spec.sequence;
  } else if (last_id != nullptr && milliseconds < last_id->milliseconds) {
    // Reject timestamps older than the latest entry.
    return XAddError::ID_NOT_INCREASING;

  } else if (last_id != nullptr && milliseconds == last_id->milliseconds) {
    // Prevent integer overflow
    if (last_id->sequence == std::numeric_limits<std::uint64_t>::max()) {
      return XAddError::ID_NOT_INCREASING;
    }
    // Increment the sequence for the same timestamp.
    sequence = last_id->sequence + 1;

  } else {
    // Start a new timestamp at sequence 0, except timestamp 0.
    sequence = (milliseconds == 0) ? 1 : 0;
  }

  const StreamId resolved_id{milliseconds, sequence};

  // Reject the reserved minimum ID.
  if (!is_stream_id_less(StreamId{0, 0}, resolved_id)) {
    return XAddError::ZERO_ID;
  }

  // Ensure the resolved ID is strictly increasing.
  if (last_id != nullptr && !is_stream_id_less(*last_id, resolved_id)) {
    return XAddError::ID_NOT_INCREASING;
  }

  return resolved_id;
}

static std::uint64_t current_unix_time_ms() {
  const auto now = std::chrono::system_clock::now();

  const auto milliseconds =
      std::chrono::duration_cast<std::chrono::milliseconds>(
          now.time_since_epoch());

  return static_cast<std::uint64_t>(milliseconds.count());
}

static std::optional<StreamId> parse_range_id(std::string_view id,
                                              std::uint64_t default_sequence) {
  if (id == "-") {
    return StreamId{0, 0};
  } else if (id == "+") {
    return StreamId{UINT64_MAX, UINT64_MAX};
  }

  if (id.find('-') != std::string_view::npos) {
    return parse_stream_id(id);
  }

  std::uint64_t milliseconds = 0;

  const auto [ptr, ec] =
      std::from_chars(id.data(), id.data() + id.size(), milliseconds);

  if (ec != std::errc{} || ptr != id.data() + id.size()) {
    return std::nullopt;
  }

  return StreamId{milliseconds, default_sequence};
}

}  // namespace miniredis
