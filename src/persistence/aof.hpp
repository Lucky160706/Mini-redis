#ifndef AOF_H
#define AOF_H

#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <filesystem>
#include <fstream>
#include <optional>

#include "../config/config.hpp"
#include "../protocol/resp.hpp"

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
//   - Does nothing if AOF is disabled.
//   - Creates the append-only directory if necessary.
//   - Preserves an existing manifest and its AOF files.
//   - If no manifest exists, creates the default incremental
//     AOF file and its corresponding manifest.
//   - Does not truncate existing incremental AOF data.
void initialize_aof(const ServerConfig& config);

// Resolves the active incremental AOF file from the manifest.
//
// Parameters:
//   - config: The finalized server configuration.
//
// Requires:
//   - AOF initialization has already completed.
//
// Ensures:
//   - Reads the configured manifest file.
//   - Locates an entry with type "i".
//   - Returns the full path to the referenced incremental file.
//   - Returns std::nullopt if no active file can be resolved.
//   - Does not modify any persistence files.
std::optional<std::filesystem::path> get_active_aof_file_path(
    const ServerConfig& config);

// Appends a command to the active incremental AOF file.
//
// Parameters:
//   - config: The finalized server configuration.
//   - args: The parsed command and its arguments.
//
// Requires:
//   - AOF initialization has already completed.
//   - The command has been successfully executed.
//
// Ensures:
//   - Does nothing and returns true if AOF is disabled.
//   - Resolves the active AOF file from the manifest.
//   - Appends the command in RESP format.
//   - Synchronizes the file if appendfsync is "always".
//   - Releases the acquired file descriptor.
//   - Returns true on success, or false on failure.
bool append_aof_command(const ServerConfig& config,
                        const std::vector<std::string>& args);

}  // namespace miniredis

#endif  // AOF_H