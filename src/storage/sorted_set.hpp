#ifndef SORTED_SET_H
#define SORTED_SET_H

#include <cstddef>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace miniredis {

// Maintains unique members ordered by their numerical scores.
class SortedSet {
 public:
  // Inserts or updates a member.
  // Returns true if a new member is inserted,
  // or false if the member already exists.
  bool add(const std::string& member, double score);

  // Returns the zero-based rank of a member, or std::nullopt if absent.
  //
  // Parameters:
  //   - member: The member whose rank is requested.
  //
  // Ensures:
  //   - Returns the rank according to score and lexicographical order.
  //   - Returns std::nullopt if the member does not exist.
  //   - Does not modify the sorted set.
  std::optional<std::size_t> zrank(const std::string& member) const;

  // Returns members within the inclusive range [start, stop].
  //
  // Parameters:
  //   - start: Zero-based starting index.
  //   - stop: Inclusive ending index.
  //
  // Ensures:
  //   - Returns members in increasing score order.
  //   - Returns an empty vector if the range is empty.
  //   - Clamps stop to the last valid index when necessary.
  //   - Does not modify the sorted set.
  std::vector<std::string> zrange(std::size_t start, std::size_t stop) const;

 private:
  std::unordered_map<std::string, double> scores_;
  std::set<std::pair<double, std::string>> ordered_;
};

}  // namespace miniredis

#endif  // SORTED_SET_H