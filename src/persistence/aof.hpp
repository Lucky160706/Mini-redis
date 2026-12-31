#ifndef AOF_H
#define AOF_H

#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>

#include "../commands/command.hpp"
#include "../config/config.hpp"
#include "../protocol/resp.hpp"
#include "../replication/replication.hpp"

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

// Reads the complete contents of the active incremental AOF file.
//
// Parameters:
//   config: The server configuration containing AOF settings.
//
// Requires:
//   AOF initialization has completed.
//
// Ensures:
//   Returns the raw AOF contents if the file is successfully read.
//   Returns std::nullopt if the active file cannot be located or read.
//   Returns an empty string if the AOF file is empty.
//   Does not modify the AOF file or database state.
std::optional<std::string> read_aof_file(const ServerConfig& config);

// Restores database state by replaying the active AOF file.
//
// Parameters:
//   config: The server configuration containing AOF settings.
//   store: The database store to restore.
//
// Requires:
//   AOF initialization has completed.
//   The server has not started accepting client connections.
//
// Ensures:
//   Returns true if AOF is disabled or recovery succeeds.
//   Returns false if the AOF cannot be read or replayed.
//   Restores the database by executing persisted commands.
//   Does not append replayed commands back into the AOF file.
//   Does not send responses to clients or propagate commands.
bool load_aof(const ServerConfig& config, Store& store);

}  // namespace miniredis

#endif  // AOF_H