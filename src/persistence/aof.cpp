#include "aof.hpp"

namespace miniredis {

void initialize_aof(const ServerConfig& config) {
  if (config.appendonly == "yes") {
    std::filesystem::path aof_dir =
        std::filesystem::path(config.dir) / config.appenddirname;

    std::filesystem::path aof_file =
        aof_dir / (config.appendfilename + ".1.incr.aof");

    std::filesystem::create_directories(aof_dir);

    std::ofstream file(aof_file, std::ios::app);
  }
}

}  // namespace miniredis