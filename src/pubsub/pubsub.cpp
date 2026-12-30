#include "pubsub.hpp"

namespace miniredis {

/*
    std::unordered_map<std::string, std::unordered_set<ClientId>> channels_;


struct SubscriptionContext {
  ClientId client_id;

  std::unordered_set<std::string> channels;  // Stores subscribed channel names

  bool is_subscribed() const { return !channels.empty(); }
};
*/

void PubSubManager::subscribe(ClientId client_id, const std::string& channel) {
  std::lock_guard lk(mutex_);

  channels_[channel].insert(client_id);
}

std::size_t PubSubManager::subscriber_count(const std::string& channel) const {
  std::lock_guard lk(mutex_);
  const auto it = channels_.find(channel);

  if (it == channels_.end()) {
    return 0;
  }

  return it->second.size();
}

void PubSubManager::remove_client(const SubscriptionContext& subscription) {
  std::lock_guard lk(mutex_);

  for (const std::string& channel : subscription.channels) {
    const auto it = channels_.find(channel);

    if (it == channels_.end()) {
      continue;
    }

    auto& clients = it->second;
    clients.erase(subscription.client_id);

    if (clients.empty()) {
      channels_.erase(it);
    }
  }
}

}  // namespace miniredis
