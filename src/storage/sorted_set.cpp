#include "sorted_set.hpp"

namespace miniredis {

bool SortedSet::add(const std::string& member, double score) {
  auto [it, inserted] = scores_.try_emplace(member, score);

  if (!inserted) {
    ordered_.erase({it->second, member});
    it->second = score;
  }

  ordered_.emplace(score, member);

  return inserted;
}

std::optional<std::size_t> SortedSet::zrank(const std::string& member) const {
  const auto score_it = scores_.find(member);

  if (score_it == scores_.end()) {
    return std::nullopt;
  }

  const double score = score_it->second;

  const auto ordered_it = ordered_.find({score, member});

  return static_cast<std::size_t>(std::distance(ordered_.begin(), ordered_it));
}

std::vector<std::string> SortedSet::zrange(std::int64_t start,
                                           std::int64_t stop) const {
  const std::int64_t size = static_cast<std::int64_t>(ordered_.size());

  // Normalize negative indexes relative to the sorted set size.
  if (start < 0) {
    start = std::max(std::int64_t{0}, start + size);
  }

  if (stop < 0) {
    stop = std::max(std::int64_t{0}, stop + size);
  }

  // Clamp the ending index to the last valid position.
  stop = std::min(size - 1, stop);

  // Reject invalid ranges.
  if (start >= size || start > stop) {
    return {};
  }

  std::vector<std::string> members;

  const std::size_t count = stop - start + 1;

  members.reserve(count);

  auto it = std::next(ordered_.begin(), start);

  for (std::size_t i = 0; i < count; ++i, ++it) {
    members.push_back(it->second);
  }

  return members;
}

std::size_t SortedSet::size() const { return ordered_.size(); }

std::optional<double> SortedSet::score(const std::string& member) const {
  auto it = scores_.find(member);

  if (it == scores_.end()) {
    return std::nullopt;
  }

  return it->second;
}

bool SortedSet::remove(const std::string& member) {
  auto it = scores_.find(member);

  if (it == scores_.end()) {
    return false;
  }

  ordered_.erase({it->second, it->first});

  scores_.erase(it);

  return true;
}

}  // namespace miniredis