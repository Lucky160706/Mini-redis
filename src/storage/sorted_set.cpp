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

}  // namespace miniredis