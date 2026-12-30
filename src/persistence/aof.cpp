#include "aof.hpp"

namespace miniredis {

void initialize_aof(const ServerConfig& config) {
  if (config.appendonly == "yes") {
    std::filesystem::path aof_dir =
        std::filesystem::path(config.dir) / config.appenddirname;

    std::filesystem::create_directories(aof_dir);
  }
}

}  // namespace miniredis