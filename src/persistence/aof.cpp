#include "aof.hpp"

namespace miniredis {

// Writes the entire payload, handling partial writes and interruptions.
static bool write_all(int fd, std::string_view payload);

std::filesystem::path get_aof_directory(const ServerConfig& config) {
  return std::filesystem::path(config.dir) / config.appenddirname;
}

std::filesystem::path get_aof_file_path(const ServerConfig& config) {
  return get_aof_directory(config) / (config.appendfilename + ".1.incr.aof");
}

std::filesystem::path get_aof_manifest_path(const ServerConfig& config) {
  return get_aof_directory(config) / (config.appendfilename + ".manifest");
}

void initialize_aof(const ServerConfig& config) {
  if (config.appendonly != "yes") {
    return;
  }

  const auto manifest_path = get_aof_manifest_path(config);

  if (std::filesystem::exists(manifest_path)) {
    return;
  }

  const auto aof_dir = get_aof_directory(config);

  const auto aof_path = get_aof_file_path(config);

  std::filesystem::create_directories(aof_dir);

  std::ofstream aof_file(aof_path, std::ios::app);
  std::ofstream manifest_file(manifest_path, std::ios::trunc);

  manifest_file << "file " << aof_path.filename().string() << " seq 1 type i\n";
}

std::optional<std::filesystem::path> get_active_aof_file_path(
    const ServerConfig& config) {
  std::filesystem::path manifest_path = get_aof_manifest_path(config);

  std::ifstream file(manifest_path);

  if (!file.is_open()) {
    return std::nullopt;
  }

  std::string file_tag;
  std::string file_name;
  std::string seq_tag;
  std::string seq;
  std::string type_tag;
  std::string type;

  file >> file_tag >> file_name >> seq_tag >> seq >> type_tag >> type;

  if (type == "i") {
    return get_aof_directory(config) / file_name;
  }

  return std::nullopt;
}

bool append_aof_command(const ServerConfig& config,
                        const std::vector<std::string>& args) {
  if (config.appendonly != "yes") {
    return true;
  }

  const auto aof_path = get_active_aof_file_path(config);

  if (!aof_path.has_value()) {
    return false;
  }

  const std::string payload = resp::encode_array(args);

  const int fd = ::open(aof_path->c_str(), O_WRONLY | O_APPEND);

  if (fd == -1) {
    return false;
  }

  bool success = write_all(fd, payload);

  if (success && config.appendfsync == "always") {
    success = (::fsync(fd) == 0);
  }

  if (::close(fd) == -1) {
    return false;
  }

  return success;
}

std::optional<std::string> read_aof_file(const ServerConfig& config) {
  const auto aof_path = get_active_aof_file_path(config);

  if (!aof_path.has_value()) {
    return std::nullopt;
  }

  std::ifstream file(aof_path.value(), std::ios::binary);

  if (!file.is_open()) {
    return std::nullopt;
  }

  std::string contents{std::istreambuf_iterator<char>(file),
                       std::istreambuf_iterator<char>()};

  return contents;
}

bool load_aof(const ServerConfig& config, Store& store) {
  if (config.appendonly != "yes") {
    return true;
  }

  std::optional<std::string> contents = read_aof_file(config);

  if (!contents.has_value()) {
    return false;
  }

  TransactionContext transaction;
  ReplicationState replication;

  std::string_view remaining(*contents);

  while (!remaining.empty()) {
    const auto result = resp::parse_next_request(remaining);

    if (result.status != resp::ParseStatus::COMPLETE ||
        result.bytes_consumed == 0 ||
        result.bytes_consumed > remaining.size()) {
      return false;
    }

    const CommandResult command =
        execute_command(result.args, store, transaction, config, replication);

    if (!command.response.empty() && command.response.front() == '-') {
      return false;
    }

    remaining.remove_prefix(result.bytes_consumed);
  }

  return true;
}

// Writes the entire payload, handling partial writes and interruptions.
static bool write_all(int fd, std::string_view payload) {
  std::size_t total_written = 0;

  while (total_written < payload.size()) {
    const ssize_t bytes_written = ::write(fd, payload.data() + total_written,
                                          payload.size() - total_written);

    if (bytes_written == -1 && errno == EINTR) {
      continue;
    }

    if (bytes_written <= 0) {
      return false;
    }

    total_written += static_cast<std::size_t>(bytes_written);
  }

  return true;
}

}  // namespace miniredis