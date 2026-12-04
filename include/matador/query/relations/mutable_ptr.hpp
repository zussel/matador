#ifndef MATADOR_MUTABLE_PTR_HPP
#define MATADOR_MUTABLE_PTR_HPP

#include "matador/query/relations/object_modification_tracker.hpp"
#include "matador/query/relations/object_proxy.hpp"

#include <memory>
#include <stdexcept>
#include <utility>

namespace matador::query {
template<class Type>
class object_ptr;

template<class Type>
class mutable_ptr final {
public:
  mutable_ptr() = default;
  mutable_ptr(const mutable_ptr &) = delete;
  mutable_ptr &operator=(const mutable_ptr &) = delete;
  mutable_ptr(mutable_ptr &&) noexcept = default;
  mutable_ptr &operator=(mutable_ptr &&) noexcept = default;

  Type *operator->() const {
    check_valid();
    return object_.get();
  }

  Type &operator*() const {
    check_valid();
    return *object_;
  }

private:
  friend class object_ptr<Type>;

  mutable_ptr(std::shared_ptr<object_proxy<Type>> proxy,
              std::shared_ptr<Type> object,
              std::weak_ptr<object_modification_tracker> tracker,
              const uint64_t proxy_generation,
              const uint64_t tracker_generation,
              const bool session_bound)
  : proxy_(std::move(proxy))
  , object_(std::move(object))
  , tracker_(std::move(tracker))
  , proxy_generation_(proxy_generation)
  , tracker_generation_(tracker_generation)
  , session_bound_(session_bound) {}

  void check_valid() const {
    if (!proxy_ || !object_ || proxy_->generation() != proxy_generation_) {
      throw std::logic_error("Cannot use mutable_ptr after its object proxy was invalidated");
    }
    if (session_bound_) {
      const auto tracker = tracker_.lock();
      if (!tracker || tracker->generation() != tracker_generation_) {
        throw std::logic_error("Cannot use mutable_ptr after its session generation was invalidated");
      }
    }
  }

  std::shared_ptr<object_proxy<Type>> proxy_;
  std::shared_ptr<Type> object_;
  std::weak_ptr<object_modification_tracker> tracker_;
  uint64_t proxy_generation_{};
  uint64_t tracker_generation_{};
  bool session_bound_{};
};
}

namespace matador {
template<class Type>
using mutable_ptr = query::mutable_ptr<Type>;
}

#endif // MATADOR_MUTABLE_PTR_HPP