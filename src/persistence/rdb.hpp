#ifndef RDB_H
#define RDB_H

#include <charconv>
#include <cstdint>
#include <string>
#include <string_view>

namespace miniredis::rdb {

// Returns the binary contents of a valid empty RDB snapshot.
std::string empty_snapshot();

}  // namespace miniredis::rdb

#endif  // RDB_H