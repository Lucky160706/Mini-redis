#ifndef SORTED_SET_H
#define SORTED_SET_H

#include <cstddef>
#include <cstdint>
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

  // Returns members within an inclusive range supporting negative indexes.
  //
  // Parameters:
  //   - start: Starting index, possibly negative.
  //   - stop: Inclusive ending index, possibly negative.
  //
  // Ensures:
  //   - Normalizes negative indexes relative to the sorted set size.
  //   - Clamps indexes according to the range requirements.
  //   - Returns members in sorted order.
  //   - Returns an empty vector if the range is empty.
  std::vector<std::string> zrange(std::int64_t start, std::int64_t stop) const;

  // Returns the number of unique members in the sorted set.
  //
  // Ensures:
  //   - Returns zero if the sorted set is empty.
  //   - Does not modify the sorted set.
  //   - Runs in constant time.
  std::size_t size() const;

  // Returns the score of a member in the sorted set.
  //
  // Parameters:
  //   - member: Name of the member.
  //
  // Ensures:
  //   - Returns the current score if the member exists.
  //   - Returns std::nullopt if the member does not exist.
  //   - Does not modify the sorted set.
  //   - Runs in constant time on average.
  std::optional<double> score(const std::string& member) const;

  // Removes a member from the sorted set.
  //
  // Parameters:
  //   - member: The member to remove.
  //
  // Ensures:
  //   - Returns true if the member was removed.
  //   - Returns false if the member does not exist.
  //   - Both internal containers remain consistent.
  bool remove(const std::string& member);

 private:
  std::unordered_map<std::string, double> scores_;
  std::set<std::pair<double, std::string>> ordered_;
};

}  // namespace miniredis

#endif  // SORTED_SET_H