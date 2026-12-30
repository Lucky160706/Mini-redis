#ifndef AOF_H
#define AOF_H

#include <filesystem>
#include <fstream>

#include "../config/config.hpp"

namespace miniredis {

// Initializes the append-only directory when AOF is enabled.
//
// Parameters:
//   - config: The server configuration.
//
// Ensures:
//   - Does nothing if appendonly is not "yes".
//   - Creates the directory config.dir / config.appenddirname.
//   - Leaves an existing directory unchanged.
//   - May throw std::filesystem::filesystem_error if creation fails.
void initialize_aof(const ServerConfig& config);

}  // namespace miniredis

#endif  // AOF_H