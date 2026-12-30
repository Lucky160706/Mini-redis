#ifndef PUB_SUB_H
#define PUB_SUB_H

#include <string>
#include <unordered_set>

namespace miniredis {

// using ClientId = std::uint64_t;

// Stores the subscription state of a single client connection.
struct SubscriptionContext {
  std::unordered_set<std::string> channels;  // Stores subscribed channel names

  // Returns whether the client has at least one active subscription.
  //
  // Ensures:
  //   - Returns true if at least one channel is subscribed.
  //   - Does not modify the subscription state.
  bool is_subscribed() const { return !channels.empty(); }
};

}  // namespace miniredis

#endif  // PUB_SUB_H