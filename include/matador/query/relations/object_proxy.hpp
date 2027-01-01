#ifndef OBJECT_PROXY_HPP
#define OBJECT_PROXY_HPP

#include "matador/query/relations/change_tracker.hpp"
#include "matador/query/relations/primary_key_resolver.hpp"
#include "matador/query/relations/object_resolver.hpp"

#include "matador/query/runtime/error_code.hpp"

#include "matador/utils/result.hpp"
#include "matador/utils/error.hpp"

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace matador::query {
template<class Type>
class object_ptr;
struct object_ptr_access;

enum class object_state : uint8_t {
  Transient,
  Persistent,
  Detached,
  Removed
};

struct owner_id_lookup_t {};
inline constexpr owner_id_lookup_t owner_id_lookup{};

template<class Type>
class object_proxy final {
  enum class object_lookup_kind : uint8_t {
    primary_key,
    owner_id
  };

public:
  object_proxy() = default;

  // Lazy
  object_proxy(std::weak_ptr<object_resolver<Type>> resolver, identifier  id)
  : resolver_(std::move(resolver))
  , pk_(std::move(id))
  , state_(object_state::Persistent) {
    inherit_tracker();
  }

  // Lazy owner lookup
  object_proxy(std::weak_ptr<object_resolver<Type>> resolver, identifier owner_id, owner_id_lookup_t)
  : owner_id_(std::move(owner_id))
  , resolver_(std::move(resolver))
  , lookup_kind_(object_lookup_kind::owner_id)
  , state_(object_state::Persistent) {
    inherit_tracker();
  }

  // Eager
  object_proxy(std::weak_ptr<object_resolver<Type>> resolver, std::shared_ptr<Type> obj)
  : obj_(std::move(obj))
  , resolver_(std::move(resolver))
  , pk_(obj_ ? primary_key_resolver::resolve_object(*obj_).pk : identifier{})
  , state_(obj_ ? object_state::Persistent : object_state::Detached) {
    inherit_tracker();
  }

  // Eager owner lookup
  object_proxy(std::weak_ptr<object_resolver<Type>> resolver, std::shared_ptr<Type> obj,
               identifier owner_id, owner_id_lookup_t)
  : owner_id_(std::move(owner_id))
  , obj_(std::move(obj))
  , resolver_(std::move(resolver))
  , pk_(obj_ ? primary_key_resolver::resolve_object(*obj_).pk : identifier{})
  , lookup_kind_(object_lookup_kind::owner_id)
  , state_(obj_ ? object_state::Persistent : object_state::Detached) {
    inherit_tracker();
  }

  // Transient
  explicit object_proxy(std::shared_ptr<Type> obj)
  : obj_(std::move(obj))
  , pk_(obj_ ? primary_key_resolver::resolve_object(*obj_).pk : identifier{}) {
  }

  void attach(std::shared_ptr<Type> obj) {
    std::lock_guard lock(mutex_);

    obj_ = std::move(obj);
    if (!obj_) {
      pk_.clear();
      state_ = object_state::Detached;
      ++generation_;
      return;
    }

    pk_ = primary_key_resolver::resolve_object(*obj_).pk;
    state_ = object_state::Persistent;
    ++generation_;
  }

  void resolver(std::weak_ptr<object_resolver<Type>> resolver) {
    std::lock_guard lock(mutex_);
    resolver_ = std::move(resolver);
    ++generation_;
  }

  void rebind_primary_key(std::weak_ptr<object_resolver<Type>> resolver, identifier pk,
                          std::shared_ptr<Type> obj = {}) {
    std::lock_guard lock(mutex_);
    resolver_ = std::move(resolver);
    lookup_kind_ = object_lookup_kind::primary_key;
    pk_ = std::move(pk);
    obj_ = std::move(obj);
    if (obj_) {
      pk_ = primary_key_resolver::resolve_object(*obj_).pk;
      state_ = object_state::Persistent;
    }
    ++generation_;
  }

  [[nodiscard]] std::shared_ptr<const Type> object() const {
    return resolve_object();
  }

  void invalidate() {
    std::lock_guard lock(mutex_);
    obj_.reset();
    resolver_.reset();
    state_ = object_state::Detached;
    ++generation_;
  }

  [[nodiscard]] const void *raw_pointer() const { return static_cast<const void *>(pointer()); }

  const Type *operator->() {
    auto *ptr = pointer();
    if (!ptr) {
      throw std::runtime_error("Cannot dereference empty object proxy");
    }
    return ptr;
  }

  const Type *operator->() const {
    auto *ptr = pointer();
    if (!ptr) {
      throw std::runtime_error("Cannot dereference empty object proxy");
    }
    return ptr;
  }

  const Type &operator*() {
    auto *ptr = pointer();
    if (!ptr) {
      throw std::runtime_error("Cannot dereference empty object proxy");
    }
    return *ptr;
  }

  const Type &operator*() const {
    auto *ptr = pointer();
    if (!ptr) {
      throw std::runtime_error("Cannot dereference empty object proxy");
    }
    return *ptr;
  }

  Type *pointer() const {
    return resolve_object().get();
  }

  [[nodiscard]] uint64_t generation() const noexcept {
    std::lock_guard lock(mutex_);
    return generation_;
  }

  [[nodiscard]] bool empty() const {
    std::lock_guard lock(mutex_);
    return !obj_ && resolver_.expired();
  }

  [[nodiscard]] bool valid() const { return !empty(); }

  [[nodiscard]] bool has_primary_key() const {
    std::lock_guard lock(mutex_);
    return !pk_.is_null();
  }

  [[nodiscard]] identifier primary_key() const {
    std::lock_guard lock(mutex_);
    return pk_;
  }

  void primary_key(const identifier &pk) {
    std::lock_guard lock(mutex_);
    pk_ = pk;
    ++generation_;
  }

  bool is_persistent() const { return is_state(object_state::Persistent); }
  bool is_transient() const { return is_state(object_state::Transient); }
  bool is_detached() const { return is_state(object_state::Detached); }
  bool is_removed() const { return is_state(object_state::Removed); }

  bool is_state(const object_state state) const {
    std::lock_guard lock(mutex_);
    return state_ == state;
  }

  void change_state(const object_state state) {
    std::lock_guard lock(mutex_);
    if (state_ != state) {
      ++generation_;
    }
    state_ = state;
    ++generation_;
  }

private:
  friend class object_ptr<Type>;
  friend struct object_ptr_access;

  result<void, error> validate_tracker_association(const std::shared_ptr<change_tracker> &tracker) const {
    if (!tracker) {
      return failure(error(error_code::Failure, "Cannot associate an empty object modification tracker"));
    }
    std::lock_guard lock(mutex_);
    if (!tracker_assigned_) {
      return ok<void>();
    }
    const auto current = tracker_.lock();
    if (!current) {
      return failure(error(error_code::Failure, "Cannot associate an object proxy with an expired session tracker"));
    }
    if (current != tracker) {
      return failure(error(error_code::Failure, "Object proxy is already owned by another session"));
    }
    return ok<void>();
  }

  result<bool, error> associate_tracker(const std::shared_ptr<change_tracker> &tracker) {
    if (!tracker) {
      return failure(error(error_code::Failure, "Cannot associate an empty object modification tracker"));
    }
    std::lock_guard lock(mutex_);
    if (tracker_assigned_) {
      const auto current = tracker_.lock();
      if (!current) {
        return failure(error(error_code::Failure, "Cannot associate an object proxy with an expired session tracker"));
      }
      if (current != tracker) {
        return failure(error(error_code::Failure, "Object proxy is already owned by another session"));
      }
      return ok(false);
    }
    tracker_ = tracker;
    tracker_assigned_ = true;
    ++generation_;
    return ok(true);
  }

  void detach_tracker() {
    std::lock_guard lock(mutex_);
    tracker_.reset();
    tracker_assigned_ = false;
    ++generation_;
  }

  [[nodiscard]] std::shared_ptr<Type> mutable_object() const {
    return resolve_object();
  }

  [[nodiscard]] std::shared_ptr<change_tracker> modification_tracker() const {
    std::lock_guard lock(mutex_);
    if (!tracker_assigned_) {
      return {};
    }
    auto tracker = tracker_.lock();
    if (!tracker) {
      throw std::logic_error("The object proxy's session tracker has expired");
    }
    return tracker;
  }

  void inherit_tracker() {
    if (const auto resolver = resolver_.lock()) {
      if (const auto tracker = resolver->change_tracker()) {
        tracker_ = tracker;
        tracker_assigned_ = true;
      }
    }
  }

  std::shared_ptr<Type> resolve_object() const {
    for (;;) {
      std::shared_ptr<object_resolver<Type>> resolver;
      identifier lookup_id;
      uint64_t generation;

      {
        std::lock_guard lock(mutex_);
        if (obj_) {
          return obj_;
        }

        resolver = resolver_.lock();
        if (!resolver) {
          return nullptr;
        }

        lookup_id = lookup_kind_ == object_lookup_kind::owner_id ? owner_id_ : pk_;
        generation = generation_;
      }

      auto current = resolver->resolve(lookup_id);
      identifier target_pk = current ? primary_key_resolver::resolve_object(*current).pk : identifier{};

      {
        std::lock_guard lock(mutex_);
        if (generation_ != generation) {
          continue;
        }
        if (!obj_ && current) {
          obj_ = std::move(current);
          pk_ = std::move(target_pk);
        }
        return obj_;
      }
    }
  }
private:
  identifier owner_id_;
  mutable std::shared_ptr<Type> obj_{};
  mutable std::weak_ptr<object_resolver<Type>> resolver_{};
  mutable identifier pk_{};
  object_lookup_kind lookup_kind_{object_lookup_kind::primary_key};
  object_state state_{object_state::Transient};
  uint64_t generation_{};
  std::weak_ptr<change_tracker> tracker_{};
  bool tracker_assigned_{};
  mutable std::mutex mutex_{};
};
}
#endif //OBJECT_PROXY_HPP
