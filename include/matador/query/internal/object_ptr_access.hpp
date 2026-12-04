#ifndef MATADOR_OBJECT_PTR_ACCESS_HPP
#define MATADOR_OBJECT_PTR_ACCESS_HPP

#include "matador/query/relations/object_ptr.hpp"

namespace matador::query {
struct object_ptr_access final {
  template<class Type>
  static object_ptr<Type> from_proxy(std::shared_ptr<object_proxy<Type>> proxy) {
    return object_ptr<Type>(std::move(proxy));
  }

  template<class Type>
  static void reset_proxy(object_ptr<Type> &ptr, std::shared_ptr<object_proxy<Type>> proxy) {
    ptr.reset(std::move(proxy));
  }
  template<class Type>
  static std::shared_ptr<object_proxy<Type>> proxy(const object_ptr<Type> &ptr) {
    return ptr.proxy_;
  }

  template<class Type>
  static std::shared_ptr<Type> object(const object_ptr<Type> &ptr) {
    return ptr.proxy_ ? ptr.proxy_->mutable_object() : nullptr;
  }

  template<class Type>
  static std::shared_ptr<Type> object(const std::shared_ptr<object_proxy<Type>> &proxy) {
    return proxy ? proxy->mutable_object() : nullptr;
  }

  template<class Type>
  static void validate_tracker_association(const object_ptr<Type> &ptr,
                                           const std::shared_ptr<object_modification_tracker> &tracker) {
    if (ptr.proxy_) {
      ptr.proxy_->validate_tracker_association(tracker);
    }
  }

  template<class Type>
  static bool associate_tracker(const object_ptr<Type> &ptr,
                                const std::shared_ptr<object_modification_tracker> &tracker) {
    if (ptr.proxy_) {
      return ptr.proxy_->try_associate_tracker(tracker);
    }
    return false;
  }

  template<class Type>
  static void detach_tracker(const object_ptr<Type> &ptr) {
    if (ptr.proxy_) {
      ptr.proxy_->detach_tracker();
    }
  }
};
}

#endif // MATADOR_OBJECT_PTR_ACCESS_HPP