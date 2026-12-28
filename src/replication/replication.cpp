#include "replication.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace miniredis {

bool initiate_handshake(Socket& upstream, const MasterEndpoint& master) {
  if (!upstream.connect(master.host, master.port)) {
    return false;
  }

  const std::string request = resp::encode_array({"PING"});

  return upstream.send_all(request);
}

}  // namespace miniredis