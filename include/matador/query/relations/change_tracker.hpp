#ifndef MATADOR_CHANGE_TRACKER_HPP
#define MATADOR_CHANGE_TRACKER_HPP

#include <cstdint>
#include <functional>
#include <memory>
#include <typeindex>

namespace matador::query {
class change_tracker {
public:
  using snapshot_restore = std::function<void()>;
  using snapshot_factory = std::function<snapshot_restore()>;

  virtual ~change_tracker() = default;

  [[nodiscard]] virtual uint64_t generation() const noexcept = 0;
  virtual void mark_modified(const std::type_index &type,
                             const std::shared_ptr<void> &object,
                             const std::shared_ptr<void> &proxy) = 0;
  virtual bool mark_modified(const std::type_index &type,
                             const std::shared_ptr<void> &object,
                             const std::shared_ptr<void> &proxy,
                             const snapshot_factory &capture) {
    (void)capture;
    mark_modified(type, object, proxy);
    return false;
  }
};
}

#endif // MATADOR_CHANGE_TRACKER_HPP