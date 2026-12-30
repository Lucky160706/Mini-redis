#ifndef SORTED_SET_H
#define SORTED_SET_H

#include <set>
#include <string>
#include <unordered_map>

namespace miniredis {

// Maintains unique members ordered by their numerical scores.
class SortedSet {
 public:
  // Inserts or updates a member.
  // Returns true if a new member is inserted,
  // or false if the member already exists.
  bool add(const std::string& member, double score);

 private:
  std::unordered_map<std::string, double> scores_;
  std::set<std::pair<double, std::string>> ordered_;
};

}  // namespace miniredis

#endif  // SORTED_SET_H