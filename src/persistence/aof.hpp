#ifndef AOF_H
#define AOF_H

#include <filesystem>
#include <fstream>

#include "../config/config.hpp"

namespace miniredis {

// Returns the configured append-only directory path.
std::filesystem::path get_aof_directory(const ServerConfig& config);

// Returns the incremental AOF file path.
std::filesystem::path get_aof_file_path(const ServerConfig& config);

// Returns the AOF manifest file path.
std::filesystem::path get_aof_manifest_path(const ServerConfig& config);

// Initializes AOF persistence files when AOF is enabled.
//
// Parameters:
//   - config: The finalized server configuration.
//
// Ensures:
//   - Does nothing if appendonly is not "yes".
//   - Creates the append-only directory if it does not exist.
//   - Creates the incremental AOF file without truncating existing data.
//   - Creates the manifest file describing the incremental AOF file.
void initialize_aof(const ServerConfig& config);

}  // namespace miniredis

#endif  // AOF_H