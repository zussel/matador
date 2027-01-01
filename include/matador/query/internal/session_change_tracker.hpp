#ifndef MATADOR_SESSION_MODIFICATION_TRACKER_HPP
#define MATADOR_SESSION_MODIFICATION_TRACKER_HPP

#include "matador/query/relations/change_tracker.hpp"

#include <algorithm>
#include <atomic>
#include <exception>
#include <functional>
#include <mutex>
#include <stdexcept>
#include <vector>

namespace matador::query {
class session_change_tracker final : public change_tracker {
public:
  using before_modify_handler = std::function<void(const std::type_index &,
                                                   const std::shared_ptr<void> &,
                                                   const std::shared_ptr<void> &)>;
  using snapshot_store_handler = std::function<bool(const void *, snapshot_restore)>;
  using snapshot_remove_handler = std::function<void(const void *)>;

  [[nodiscard]] uint64_t generation() const noexcept override {
    return generation_.load();
  }

  void mark_modified(const std::type_index &type,
                     const std::shared_ptr<void> &object,
                     const std::shared_ptr<void> &proxy) override {
    (void)mark_modified(type, object, proxy, {});
  }

  bool mark_modified(const std::type_index &type,
                     const std::shared_ptr<void> &object,
                     const std::shared_ptr<void> &proxy,
                     const snapshot_factory &capture) override {
    before_modify_handler handler;
    snapshot_remove_handler remove_snapshot;
    bool captured = false;
    const void *identity = object.get();
    {
      std::lock_guard lock(mutex_);
      handler = before_modify_handler_;
      remove_snapshot = snapshot_remove_handler_;
      if (transaction_active_.load() && !handler) {
        throw std::logic_error("Transactional modification requires an update queue");
      }
      if (transaction_active_.load() && capture) {
        if (!snapshot_store_handler_) {
          throw std::logic_error("Transactional modification requires a snapshot context");
        }
        auto restore = capture();
        captured = snapshot_store_handler_(identity, std::move(restore));
      }
    }
    if (handler) {
      try {
        handler(type, object, proxy);
      } catch (...) {
        if (captured && remove_snapshot) {
          remove_snapshot(identity);
        }
        throw;
      }
    }
    return captured;
  }

  void before_modify_handler_set(before_modify_handler handler) {
    std::lock_guard lock(mutex_);
    before_modify_handler_ = std::move(handler);
  }

  void invalidate_handles() noexcept {
    ++generation_;
  }

  void transaction_active(bool active) noexcept {
    transaction_active_.store(active);
  }

  void begin_transaction(snapshot_store_handler store_snapshot, snapshot_remove_handler remove_snapshot) {
    std::lock_guard lock(mutex_);
    snapshot_store_handler_ = std::move(store_snapshot);
    snapshot_remove_handler_ = std::move(remove_snapshot);
    transaction_active_.store(true);
    ++generation_;
  }

  void complete_transaction() noexcept {
    std::lock_guard lock(mutex_);
    snapshot_store_handler_ = {};
    snapshot_remove_handler_ = {};
    transaction_active_.store(false);
    ++generation_;
  }

private:
  std::atomic<uint64_t> generation_{};
  std::atomic<bool> transaction_active_{};
  mutable std::mutex mutex_{};
  before_modify_handler before_modify_handler_{};
  snapshot_store_handler snapshot_store_handler_{};
  snapshot_remove_handler snapshot_remove_handler_{};
};
}

#endif // MATADOR_SESSION_MODIFICATION_TRACKER_HPP