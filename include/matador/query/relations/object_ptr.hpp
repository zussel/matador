#ifndef OBJECT_PTR_HPP
#define OBJECT_PTR_HPP

#include "matador/query/mapping/snapshot_service.hpp"
#include "matador/query/model/identifier.hpp"
#include "matador/query/relations/mutable_ptr.hpp"
#include "matador/query/relations/object_proxy.hpp"

#include <memory>

namespace matador::query {
struct object_ptr_access;
template<class Type>
change_tracker::snapshot_restore capture_transaction_snapshot(const std::shared_ptr<Type> &object, const std::shared_ptr<object_proxy<Type>> &proxy);

struct null_object_ptr_t {
  constexpr null_object_ptr_t() = default;
};

inline constexpr null_object_ptr_t nullobj{};

template <typename Type>
class object_ptr final {
public:
  object_ptr()
  : proxy_(std::make_shared<object_proxy<Type>>()) {}

  object_ptr(null_object_ptr_t) {}

  explicit object_ptr(std::shared_ptr<Type> obj)
  : proxy_(std::make_shared<object_proxy<Type>>(std::move(obj))) {}

  object_ptr(const object_ptr &other) = default;
  object_ptr(object_ptr &&other) noexcept = default;
  object_ptr& operator=(const object_ptr &other) = default;
  object_ptr& operator=(object_ptr &&other) noexcept = default;

  object_ptr& operator=(null_object_ptr_t) {
    proxy_.reset();
    return *this;
  }

  bool operator==(const object_ptr &other) const {
    if (proxy_ == other.proxy_) {
      return true;
    }

    if (!proxy_ || !other.proxy_) {
      return false;
    }

    if (has_primary_key() && other.has_primary_key()) {
      return primary_key() == other.primary_key();
    }

    return false;
  }

  bool operator==(null_object_ptr_t) const {
    return empty();
  }

  bool operator!=(const object_ptr &other) const { return !operator==(other); }
  bool operator!=(null_object_ptr_t) const { return !empty(); }

  using value_type = Type;

  const Type *operator->() const {
    return checked_get();
  }

  const Type &operator*() const {
    return *checked_get();
  }

  [[nodiscard]] bool empty() const {
    return proxy_ == nullptr || proxy_->empty();
  }

  const Type *get() const {
    return proxy_ ? proxy_->pointer() : nullptr;
  }

  [[nodiscard]] std::shared_ptr<const Type> object() const {
    auto entity = proxy_ ? proxy_->object() : nullptr;
    if (!entity) {
      return {};
    }
    auto owner = std::make_shared<std::pair<std::shared_ptr<object_proxy<Type>>, std::shared_ptr<const Type>>>(proxy_, entity);

    return std::shared_ptr<const Type>(owner, entity.get());
  }

  [[nodiscard]] mutable_ptr<Type> modify() const {
    if (!proxy_) {
      throw std::runtime_error("Cannot modify empty object_ptr");
    }
    if (proxy_->is_removed()) {
      throw std::runtime_error("Cannot modify removed object_ptr");
    }

    auto object = proxy_->mutable_object();
    if (!object) {
      throw std::runtime_error("Cannot modify unresolved object_ptr");
    }

    const auto tracker = proxy_->modification_tracker();
    if (tracker) {
      tracker->mark_modified(typeid(Type), std::static_pointer_cast<void>(object),
                             std::static_pointer_cast<void>(proxy_), [object, proxy = proxy_] {
                               return capture_transaction_snapshot(object, proxy);
                             });
    }

    return mutable_ptr<Type>(proxy_, std::move(object), tracker, proxy_->generation(),
                             tracker ? tracker->generation() : 0, static_cast<bool>(tracker));
  }

  void reset() {
    proxy_.reset();
  }

  [[nodiscard]] std::shared_ptr<object_proxy<Type>> proxy() const {
    return proxy_;
  }

  explicit operator bool() const {
    return valid();
  }

  [[nodiscard]] bool valid() const {
    return proxy_ != nullptr && !proxy_->empty();
  }

  [[nodiscard]] bool has_primary_key() const {
    return proxy_ != nullptr && proxy_->has_primary_key();
  }

  [[nodiscard]] identifier primary_key() const {
    return proxy_ ? proxy_->primary_key() : identifier{};
  }

  void primary_key(const identifier &pk) {
    ensure_proxy();
    proxy_->primary_key(pk);
  }

  [[nodiscard]] bool is_persistent() const {
    return proxy_ != nullptr && proxy_->is_persistent();
  }

  [[nodiscard]] bool is_transient() const {
    return proxy_ != nullptr && proxy_->is_transient();
  }

  [[nodiscard]] bool is_detached() const {
    return proxy_ != nullptr && proxy_->is_detached();
  }

  [[nodiscard]] bool is_removed() const {
    return proxy_ != nullptr && proxy_->is_removed();
  }

  [[nodiscard]] bool is_state(const object_state state) const {
    return proxy_ != nullptr && proxy_->is_state(state);
  }

  void change_state(object_state s) const {
    if (proxy_) {
      proxy_->change_state(s);
    }
  }

private:
  friend struct object_ptr_access;

  explicit object_ptr(std::shared_ptr<object_proxy<Type>> obj)
  : proxy_(std::move(obj)) {}

  void reset(std::shared_ptr<object_proxy<Type>> proxy) {
    proxy_ = std::move(proxy);
  }

  const Type *checked_get() const {
    auto *ptr = get();
    if (!ptr) {
      throw std::runtime_error("Cannot dereference empty object_ptr");
    }
    return ptr;
  }

  void ensure_proxy() {
    if (!proxy_) {
      proxy_ = std::make_shared<object_proxy<Type>>();
    }
  }

private:
  std::shared_ptr<object_proxy<Type>> proxy_{};
};

template<class Type>
change_tracker::snapshot_restore capture_transaction_snapshot(const std::shared_ptr<Type> &object, const std::shared_ptr<object_proxy<Type>> &proxy) {
  if (!object || !proxy) {
    throw std::invalid_argument("Cannot snapshot an empty transaction object");
  }
  auto result = detail::snapshot_service::capture(*object);
  auto snapshot = std::make_shared<object_snapshot>(*result);
  return [object, snapshot = std::move(snapshot)] {
    (void)object;
    snapshot->restore();
  };
}

template<typename>
struct is_object_ptr : std::false_type {
};

template<typename Type>
struct is_object_ptr<object_ptr<Type> > : std::true_type {
};

template<class Type, typename... Args>
object_ptr<Type> make_object(Args &&... args) {
  return object_ptr<Type>(std::make_shared<Type>(std::forward<Args>(args)...));
}
}

namespace matador {
template <typename Type>
using object_ptr = query::object_ptr<Type>;
}

#endif //OBJECT_PTR_HPP
