#ifndef PUB_SUB_H
#define PUB_SUB_H

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace miniredis {

using ClientId = std::uint64_t;

// Stores the subscription state of a single client connection.
struct SubscriptionContext {
  ClientId client_id;

  std::unordered_set<std::string> channels;  // Stores subscribed channel names

  // Returns whether the client has at least one active subscription.
  //
  // Ensures:
  //   - Returns true if at least one channel is subscribed.
  //   - Does not modify the subscription state.
  bool is_subscribed() const { return !channels.empty(); }
};

// Manages channel subscriptions across all client connections.
class PubSubManager {
 public:
  // Registers a client subscription to a channel.
  void subscribe(ClientId client_id, const std::string& channel);

  // Returns the number of clients subscribed to a channel.
  std::size_t subscriber_count(const std::string& channel) const;

  // Removes client from all its subscribed channels
  void remove_client(const SubscriptionContext& subscription);

 private:
  std::unordered_map<std::string, std::unordered_set<ClientId>> channels_;

  mutable std::mutex mutex_;
};

}  // namespace miniredis

#endif  // PUB_SUB_H