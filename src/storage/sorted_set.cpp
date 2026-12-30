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

std::optional<std::size_t> SortedSet::rank(const std::string& member) const {
  const auto score_it = scores_.find(member);

  if (score_it == scores_.end()) {
    return std::nullopt;
  }

  const double score = score_it->second;

  const auto ordered_it = ordered_.find({score, member});

  return static_cast<std::size_t>(std::distance(ordered_.begin(), ordered_it));
}

}  // namespace miniredis