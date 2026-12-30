#include "aof.hpp"

namespace miniredis {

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

  const auto aof_dir = get_aof_directory(config);

  const auto aof_path = get_aof_file_path(config);

  const auto manifest_path = get_aof_manifest_path(config);

  std::filesystem::create_directories(aof_dir);

  std::ofstream aof_file(aof_path, std::ios::app);
  std::ofstream manifest_file(manifest_path, std::ios::trunc);

  manifest_file << "file " << aof_path.filename().string() << " seq 1 type i\n";
}

}  // namespace miniredis