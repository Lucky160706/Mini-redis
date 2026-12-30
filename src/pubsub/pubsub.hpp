#ifndef PUB_SUB_H
#define PUB_SUB_H

#include <string>
#include <unordered_set>

namespace miniredis {

// using ClientId = std::uint64_t;

// Stores the subscription state of a single client connection.
struct SubscriptionContext {
  std::unordered_set<std::string> channels;  // Stores subscribed channel names
};

// // Manages channel subscriptions and subscriber connections.
// class PubSubManager {
//     public:
//         // Public APIs will be introduced in later tasks.

//     private:
//         // Declare the required data structures here.
// }

}  // namespace miniredis

#endif  // PUB_SUB_H