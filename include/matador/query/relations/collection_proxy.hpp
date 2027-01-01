#ifndef MATADOR_COLLECTION_PROXY_HPP
#define MATADOR_COLLECTION_PROXY_HPP

#include "matador/query/relations/abstract_collection_proxy.hpp"
#include "matador/query/relations/object_ptr.hpp"

#include <algorithm>
#include <atomic>
#include <mutex>
#include <vector>

namespace matador::query {

template<typename Type>
class collection_proxy : public abstract_collection_proxy<Type> {
public:
  using value_type = Type;
  using iterator = typename abstract_collection_proxy<Type>::iterator;
  using const_iterator = typename abstract_collection_proxy<Type>::const_iterator;

  collection_proxy() = default;

  // Lazy - creates attached proxy that resolves on first access
  collection_proxy(std::weak_ptr<collection_resolver<Type>> resolver, identifier owner_id)
  : owner_id_(std::move(owner_id)), resolver_(std::move(resolver)), state_(collection_proxy_state::attached) {}

  // Eager - creates attached proxy with pre-loaded items
  collection_proxy(std::weak_ptr<collection_resolver<Type>> resolver, std::vector<Type> items)
  : abstract_collection_proxy<Type>(items)
  , loaded_{true}, resolver_(std::move(resolver)), state_(collection_proxy_state::attached) {}

  // Transient - creates standalone collection not bound to session
  explicit collection_proxy(std::vector<Type> items)
  : abstract_collection_proxy<Type>(items)
  , loaded_{true} {}

  [[nodiscard]] const identifier& owner_id() const override {
    return owner_id_;
  }

  [[nodiscard]] std::shared_ptr<abstract_collection_proxy<Type>> snapshot() const override {
    auto result = std::make_shared<collection_proxy>();
    std::lock_guard lock(mutex_);
    result->items_ = this->items_;
    result->owner_info_ = this->owner_info_;
    result->owner_id_ = owner_id_;
    result->loaded_.store(loaded_.load());
    result->resolver_ = resolver_;
    result->state_ = state_;
    return result;
  }

  void restore(const abstract_collection_proxy<Type> &source) override {
    const auto *snapshot_proxy = dynamic_cast<const collection_proxy*>(&source);
    if (!snapshot_proxy) {
      throw std::invalid_argument("Cannot restore collection from an incompatible proxy snapshot");
    }
    if (snapshot_proxy == this) {
      return;
    }
    std::scoped_lock lock(mutex_, snapshot_proxy->mutex_);
    this->items_ = snapshot_proxy->items_;
    this->owner_info_ = snapshot_proxy->owner_info_;
    owner_id_ = snapshot_proxy->owner_id_;
    loaded_.store(snapshot_proxy->loaded_.load());
    resolver_ = snapshot_proxy->resolver_;
    state_ = snapshot_proxy->state_;
  }

  [[nodiscard]] collection_proxy_state state() const {
    return state_;
  }

  void attach(std::weak_ptr<collection_resolver<Type>> resolver, identifier owner_id) override {
    std::lock_guard lock(mutex_);
    if (state_ != collection_proxy_state::transient) {
      return;
    }
    if (resolver.expired() || !owner_id.is_valid()) {
      throw std::invalid_argument("Collection proxy requires a resolver and a valid owner id");
    }
    owner_id_ = std::move(owner_id);
    resolver_ = std::move(resolver);
    state_ = collection_proxy_state::attached;
    loaded_ = false;
  }

  iterator begin() override {
    resolve();
    return this->items_.begin();
  }

  iterator end() override {
    resolve();
    return this->items_.end();
  }

  const_iterator begin() const override {
    const_cast<collection_proxy*>(this)->resolve();
    return this->items_.cbegin();
  }

  const_iterator end() const override {
    const_cast<collection_proxy*>(this)->resolve();
    return this->items_.cend();
  }

  const_iterator cbegin() const override {
    const_cast<collection_proxy*>(this)->resolve();
    return this->items_.cbegin();
  }

  const_iterator cend() const override {
    const_cast<collection_proxy*>(this)->resolve();
    return this->items_.cend();
  }

  void push_back(const value_type& value) override {
    resolve();
    this->items_.emplace_back(value);
  }

  [[nodiscard]] size_t size() override {
    resolve();
    return this->items_.size();
  }

  [[nodiscard]] size_t size() const override {
    const_cast<collection_proxy*>(this)->resolve();
    return this->items_.size();
  }

  [[nodiscard]] bool empty() override {
    resolve();
    return this->items_.empty();
  }

  [[nodiscard]] bool empty() const override {
    const_cast<collection_proxy*>(this)->resolve();
    return this->items_.empty();
  }

private:
  void resolve() {
    // Double-checked locking pattern: check before acquiring lock
    if (loaded_) {
      return;
    }

    std::lock_guard lock(mutex_);

    // Check again inside the lock to prevent TOCTOU race
    if (loaded_) {
      return;
    }

    auto resolver = resolver_.lock();
    if (!resolver) {
      if (state_ != collection_proxy_state::transient) {
        state_ = collection_proxy_state::detached;
        throw std::runtime_error("Detached collection proxy: resolver expired (session may have ended)");
      }
      return;
    }

    auto resolved = resolver->resolve(owner_id_);
    auto merged = this->items_;
    for (const auto &item : resolved) {
      if constexpr (is_object_ptr<Type>::value) {
        const auto key = item.primary_key();
        if (item.is_persistent() && key.is_valid() &&
            std::any_of(merged.begin(), merged.end(), [&key](const auto &existing) {
              return existing.is_persistent() && existing.primary_key() == key;
            })) {
          continue;
        }
      }
      merged.push_back(item);
    }
    this->items_ = std::move(merged);
    loaded_ = true;
  }

private:
  identifier owner_id_;
  std::atomic_bool loaded_{false};
  std::weak_ptr<collection_resolver<Type>> resolver_{};
  mutable std::mutex mutex_{};
  collection_proxy_state state_{collection_proxy_state::transient};
};
}
#endif //MATADOR_COLLECTION_PROXY_HPP