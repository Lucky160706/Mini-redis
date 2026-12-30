#include "pubsub.hpp"

namespace miniredis {

void PubSubManager::subscribe(ClientId client_id,
                              const std::shared_ptr<Socket>& socket,
                              const std::string& channel) {
  std::lock_guard lk(mutex_);

  client_sockets_.try_emplace(client_id, socket);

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

  client_sockets_.erase(subscription.client_id);
}

std::size_t PubSubManager::publish(const std::string& channel,
                                   const std::string& message) const {
  std::lock_guard lk(mutex_);

  const auto it = channels_.find(channel);

  if (it == channels_.end()) {
    return 0;
  }

  const auto& clients = it->second;

  const std::string payload = resp::encode_array({"message", channel, message});

  for (const ClientId client_id : clients) {
    const auto socket_it = client_sockets_.find(client_id);

    if (socket_it == client_sockets_.end()) {
      continue;
    }

    if (auto socket = socket_it->second.lock()) {
      socket->send_all(payload);
    }
  }

  return clients.size();
}

void PubSubManager::unsubscribe(ClientId client_id,
                                const std::string& channel) {
  std::lock_guard lk(mutex_);

  const auto it = channels_.find(channel);

  if (it == channels_.end()) {
    return;
  }

  auto& clients = it->second;

  clients.erase(client_id);

  if (clients.empty()) {
    channels_.erase(it);
  }
}

}  // namespace miniredis
