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

std::vector<std::string> SortedSet::zrange(std::size_t start,
                                           std::size_t stop) const {
  const std::size_t size = ordered_.size();

  // Reject invalid ranges and clamp stop to the last valid index.
  if (start >= size || start > stop) {
    return {};
  }
  stop = std::min(stop, size - 1);

  std::vector<std::string> members;

  const std::size_t count = stop - start + 1;

  members.reserve(count);

  auto it = std::next(ordered_.begin(), start);

  for (std::size_t i = 0; i < count; ++i, ++it) {
    members.push_back(it->second);
  }

  return members;
}

}  // namespace miniredis