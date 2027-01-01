#ifndef MATADOR_SNAPSHOT_SERVICE_HPP
#define MATADOR_SNAPSHOT_SERVICE_HPP

#include "matador/query/mapping/access.hpp"

#include "matador/query/relations/change_tracker.hpp"
#include "matador/query/relations/abstract_collection_proxy.hpp"
#include "matador/query/runtime/error_code.hpp"

#include "matador/utils/error.hpp"
#include "matador/utils/result.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace matador::query {
class object_snapshot {
public:
  using restore_action = std::function<void()>;

  explicit object_snapshot(std::vector<restore_action> actions)
  : actions_(std::move(actions)) {}

  void restore() const {
    for (const auto &action : actions_) {
      action();
    }
  }

  [[nodiscard]] std::size_t size() const noexcept {
    return actions_.size();
  }

private:
  std::vector<restore_action> actions_;
};

namespace detail {
template<class Type>
struct is_optional_string_view : std::false_type {};

template<>
struct is_optional_string_view<std::optional<std::string_view>> : std::true_type {};

template<class Type, class = void>
struct is_query_collection : std::false_type {};

template<class Type>
struct is_query_collection<Type, std::void_t<
  decltype(std::declval<Type &>().proxy()),
  decltype(std::declval<Type &>().restore_proxy(std::declval<decltype(std::declval<Type &>().proxy())>())),
  decltype(std::declval<Type &>().reset(std::declval<decltype(std::declval<Type &>().proxy())>()))
>> : std::true_type {};

class snapshot_service {
public:
  template<class Type>
  static result<object_snapshot, error> capture(Type &object) {
    try {
      snapshot_service builder;
      access::process(builder, object);
      return ok(std::move(builder).finish());
    } catch (const std::exception &e) {
      return failure(error(error_code::Failure, e.what()));
    }
  }

  template<class Base>
  void on_base(const Base &base) {
    access::process(*this, base);
  }

  template<class Type>
  void on_primary_key(const char *, Type &value, const primary_key_options &) {
    capture_object(value);
  }

  template<class Type>
  void on_revision(const char *, Type &value) {
    capture_object(value);
  }

  template<class Type>
  void on_attribute(const char *, Type &value, const column_options &) {
    capture_object(value);
  }

  template<class Type>
  void on_belongs_to(const char *, Type &relation, const foreign_key_options &) {
    capture_object(relation);
  }

  template<class Type>
  void on_has_one(const char *, Type &relation, const char *, const foreign_key_options &) {
    capture_object(relation);
  }

  template<class Type>
  void on_has_many(const char *, Type &relations, const char *, const foreign_key_options &) {
    capture_collection(relations);
  }

  template<class Type>
  void on_has_many(const char *, Type &relations, const foreign_key_options &) {
    capture_collection(relations);
  }

  template<class Type>
  void on_has_many_to_many(const char *, Type &relations, const char *, const char *, const foreign_key_options &) {
    capture_collection(relations);
  }

  template<class Type>
  void on_has_many_to_many(const char *, Type &relations, const foreign_key_options &) {
    capture_collection(relations);
  }

  [[nodiscard]] object_snapshot finish() && {
    return object_snapshot(std::move(actions_));
  }

private:
  template<class Type>
  void capture_object(Type &value) {
    using value_type = std::decay_t<Type>;
    if constexpr (std::is_copy_constructible_v<value_type> && std::is_copy_assignable_v<value_type>) {
      value_type baseline(value);
      auto *field = &value;
      actions_.emplace_back([field, baseline = std::move(baseline)] { *field = baseline; });
    } else {
      throw std::invalid_argument("Transaction snapshot does not support a non-copyable mapped field");
    }
  }

  template<class Type>
  void capture_collection(Type &relations) {
    if constexpr (is_query_collection<std::decay_t<Type>>::value) {
      auto original_proxy = relations.proxy();
      auto proxy_snapshot = original_proxy ? original_proxy->snapshot() : std::shared_ptr<abstract_collection_proxy<typename Type::value_type>>();{};
      auto *field = &relations;
      actions_.emplace_back([field, original_proxy = std::move(original_proxy), proxy_snapshot = std::move(proxy_snapshot)] {
        if (original_proxy && proxy_snapshot) {
          original_proxy->restore(*proxy_snapshot);
        }
        field->reset(original_proxy);
      });
    } else {
      capture(relations);
    }
  }

  std::vector<object_snapshot::restore_action> actions_;
};
}
}

#endif // MATADOR_SNAPSHOT_SERVICE_HPP
