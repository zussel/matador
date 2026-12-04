#ifndef QUERY_QUERY_RESULT_IMPL_HPP
#define QUERY_QUERY_RESULT_IMPL_HPP

#include "matador/query/mapping/access.hpp"
#include "matador/query/mapping/default_type_traits.hpp"
#include "matador/query/model/column_options.hpp"
#include "matador/query/model/foreign_key_options.hpp"
#include "matador/query/model/identifier.hpp"
#include "matador/query/model/primary_key_options.hpp"

#include "matador/query/model/column.hpp"
#include "matador/query/model/record.hpp"
#include "matador/query/interface/query_result_reader.hpp"
#include "matador/query/internal/collection_utils.hpp"
#include "matador/query/internal/object_utils.hpp"
#include "matador/query/internal/object_ptr_access.hpp"
#include "matador/query/internal/identifier_discover_service.hpp"
#include "matador/query/internal/identifier_reader.hpp"
#include "matador/query/internal/primary_key_reader.hpp"
#include "matador/query/resolver_service.hpp"

#include "matador/query/relations/collection.hpp"
#include "matador/query/relations/join_columns_collector.hpp"
#include "matador/query/relations/object_proxy.hpp"
#include "matador/query/relations/object_ptr.hpp"
#include "matador/utils/error_exception.hpp"

#include <memory>
#include <stack>
#include <string>
#include <type_traits>
#include <typeindex>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace matador::query {
class query_result_impl {
public:
  query_result_impl(std::unique_ptr<query_result_reader> &&reader,
                    std::vector<column> prototype,
                    const std::shared_ptr<resolver_service>& resolver,
                    const std::type_index& result_type,
                    size_t column_index = 0);

  template<typename BaseType>
  static void on_base(const BaseType&) {}
  template<typename ValueType>
  void on_primary_key(const char *id, ValueType &value, const primary_key_options& attr) {
    data_type_traits<ValueType>::read_value(*reader_, id, column_index_++, value, attr.size());
    if (type_stack_.size() == 1) {
      last_pk_ = current_pk_;
      current_pk_ = value;
    }
  }

  void on_revision(const char *id, uint64_t &rev);

  template<class Type>
  void on_attribute(const char *id, Type &x, const column_options &/*attr*/) {
    data_type_traits<Type>::read_value(*reader_, id, column_index_++, x);
  }

  void on_attribute(const char *id, char *value, const column_options &attr);
  void on_attribute(const char *id, std::string &value, const column_options &attr);
  void on_attribute(const char *id, column_value &val, const column_options &attr);

  template<class Pointer>
  void on_belongs_to(const char * /*id*/, Pointer &x, const foreign_key_options &attr);
  template<class PointerType>
  void on_has_one(const char * /*id*/, object_ptr<PointerType> &x, const char * /*join_column*/, const foreign_key_options &attr);
  template<class CollectionType>
  void on_has_many(const char * /*id*/, CollectionType &cont, const char *join_column, const foreign_key_options &attr, std::enable_if_t<is_object_ptr<typename CollectionType::value_type>::value> * = nullptr);
  template<class CollectionType>
  void on_has_many(const char * /*id*/, CollectionType &, const char * /*join_column*/, const foreign_key_options &/*attr*/, std::enable_if_t<!is_object_ptr<typename CollectionType::value_type>::value> * = nullptr);
  template <class CollectionType>
  void on_has_many_to_many(const char *id, CollectionType &, const char * /*join_column*/, const char * /*inverse_join_column*/, const foreign_key_options &attr);
  template<class CollectionType>
  void on_has_many_to_many(const char *, CollectionType &, const foreign_key_options &attr);

  template<class Type>
  void bind(const Type &obj) {
    reader_->bind(obj);
  }

  [[nodiscard]] bool pk_has_changed() const {
    return !last_pk_.is_null() && last_pk_ != current_pk_;
  }

  template<class Type>
  bool fetch(Type &obj);
  bool fetch(record &rec);

  [[nodiscard]] const std::vector<column> &prototype() const;

private:
  template<class Type>
  identifier discover_current_primary_key(const Type &obj) {
    identifier_discover_service resolver(*reader_);
    return resolver.discover(obj);
  }

  class type_stack_guard {
  public:
    type_stack_guard(std::stack<std::type_index> &stack, const std::type_index type)
    : stack_(stack) {
      stack_.push(type);
    }

    ~type_stack_guard() {
      stack_.pop();
    }

    type_stack_guard(const type_stack_guard &) = delete;
    type_stack_guard &operator=(const type_stack_guard &) = delete;

  private:
    std::stack<std::type_index> &stack_;
  };

  class owner_context_guard {
  public:
    owner_context_guard(std::stack<object_key> &stack, std::type_index type, identifier id)
    : stack_(stack) {
      stack_.push(object_key{type, std::move(id)});
    }

    ~owner_context_guard() {
      stack_.pop();
    }

    owner_context_guard(const owner_context_guard &) = delete;
    owner_context_guard &operator=(const owner_context_guard &) = delete;

  private:
    std::stack<object_key> &stack_;
  };

  template<class Type>
  std::shared_ptr<Type> read_eager_object() {
    auto obj = std::make_shared<Type>();
    identifier_discover_service resolver(*reader_, column_index_);
    auto owner_id = resolver.discover(*obj);
    owner_context_guard owner_guard(owner_context_stack_, typeid(Type), std::move(owner_id));
    type_stack_guard guard(type_stack_, typeid(Type));
    access::process(*this, *obj);
    return obj;
  }

private:
  size_t column_index_ = 0;
  std::vector<column> prototype_;
  std::unique_ptr<query_result_reader> reader_;
  std::shared_ptr<resolver_service> resolver_;
  const std::type_index result_type_;
  identifier_reader id_reader_;
  primary_key_reader pk_reader_;
  std::stack<std::type_index> type_stack_;
  std::stack<object_key> owner_context_stack_;
  identifier current_pk_{};
  identifier last_pk_{};
  std::unordered_set<collection_composite_key, collection_composite_key_hash> initialized_collections_;
  std::unordered_map<collection_composite_key, std::unordered_set<identifier>,
                     collection_composite_key_hash> eager_collection_ids_;
};

template <class PointerType>
void query_result_impl::on_belongs_to(const char*, PointerType& x, const foreign_key_options& attr) {
  const auto resolver = resolver_->resolver<typename PointerType::value_type>();
  if (attr.fetch() == fetch_type::Lazy) {
    typename PointerType::value_type obj;
    auto pk = id_reader_.read(obj, column_index_++);
    x = pk.is_valid()
      ? object_ptr_access::from_proxy(std::make_shared<object_proxy<typename PointerType::value_type>>(resolver, pk))
      : nullobj;
  } else {
    auto obj = read_eager_object<typename PointerType::value_type>();
    PointerType ptr = object_ptr_access::from_proxy(std::make_shared<object_proxy<typename PointerType::value_type>>(resolver, obj));
    x = ptr.primary_key().is_valid() ? std::move(ptr) : nullobj;
  }
}

template <class PointerType>
void query_result_impl::on_has_one(const char*, object_ptr<PointerType>& x, const char *join_column, const foreign_key_options& attr) {
  const auto &owner_type = owner_context_stack_.empty() ? result_type_ : owner_context_stack_.top().type;
  const auto owner_id = owner_context_stack_.empty() ? current_pk_ : owner_context_stack_.top().id;
  const auto resolver = resolver_->joined_object_resolver<PointerType>(owner_type, join_column);
  if (attr.fetch() == fetch_type::Lazy) {
    object_ptr_access::reset_proxy(x, std::make_shared<object_proxy<PointerType>>(resolver, owner_id, owner_id_lookup));
  } else {
    auto obj = read_eager_object<PointerType>();
    object_ptr<PointerType> ptr = object_ptr_access::from_proxy(std::make_shared<object_proxy<PointerType>>(resolver, obj, owner_id, owner_id_lookup));
    x = ptr.primary_key().is_valid() ? std::move(ptr) : nullobj;
  }
}

template <class CollectionType>
void query_result_impl::on_has_many(const char *, CollectionType &cont, const char *join_column, const foreign_key_options &attr, std::enable_if_t<is_object_ptr<typename CollectionType::value_type>::value> *) {
  using value_type = typename CollectionType::value_type::value_type;
  auto object_resolver = resolver_->resolver<value_type>();
  auto resolver = resolver_->joined_collection_resolver<typename CollectionType::value_type>(result_type_, join_column);

  if (attr.fetch() == fetch_type::Lazy) {
    cont.reset(std::make_shared<collection_proxy<typename CollectionType::value_type>>(resolver, current_pk_));
  } else {
    const collection_composite_key key{result_type_, typeid(typename CollectionType::value_type), join_column};
    if (initialized_collections_.insert(key).second) {
      cont.reset(std::make_shared<collection_proxy<typename CollectionType::value_type>>(resolver, std::vector<typename CollectionType::value_type>()));
    }

    auto obj = read_eager_object<value_type>();
    auto ptr = object_ptr_access::from_proxy(std::make_shared<object_proxy<value_type>>(object_resolver, obj));
    if (ptr.primary_key().is_valid() && eager_collection_ids_[key].insert(ptr.primary_key()).second) {
      cont.push_back(ptr);
    }
  }
}
template <class CollectionType>
void query_result_impl::on_has_many(const char *id, CollectionType &cont, const char *join_column, const foreign_key_options &attr, std::enable_if_t<!is_object_ptr<typename CollectionType::value_type>::value> *) {
  using value_type = typename CollectionType::value_type;
  if constexpr (std::is_same_v<CollectionType, collection<value_type>>) {
    auto resolver = resolver_->joined_collection_resolver<value_type>(result_type_, join_column);

    if (attr.fetch() == fetch_type::Lazy) {
      cont.reset(std::make_shared<collection_proxy<value_type>>(resolver, current_pk_));
    } else {
      if (initialized_collections_.insert({result_type_, typeid(value_type), std::string{id}}).second) {
        cont.reset(std::make_shared<collection_proxy<value_type>>(resolver, std::vector<value_type>()));
      }

      value_type value;
      data_type_traits<value_type>::read_value(*reader_, id, column_index_++, value, sizeof(value_type));
      cont.push_back(value);
    }
  } else if (attr.fetch() == fetch_type::Eager) {
    const collection_composite_key key{result_type_, typeid(value_type), id};
    if (initialized_collections_.insert(key).second) {
      cont.clear();
    }

    value_type value;
    data_type_traits<value_type>::read_value(*reader_, id, column_index_++, value, sizeof(value_type));
    cont.push_back(std::move(value));
  }
}

template <class CollectionType>
void query_result_impl::on_has_many_to_many(const char *id, CollectionType &cont, const char *join_column, const char *, const foreign_key_options &attr) {
  using value_type = typename CollectionType::value_type::value_type;
  auto object_resolver = resolver_->resolver<value_type>();
  auto resolver = resolver_->joined_collection_resolver<typename CollectionType::value_type>(result_type_, join_column);
  if (attr.fetch() == fetch_type::Lazy) {
    cont.reset(std::make_shared<collection_proxy<typename CollectionType::value_type>>(resolver, current_pk_));
  } else {
    const collection_composite_key key{result_type_, typeid(typename CollectionType::value_type), id};
    if (initialized_collections_.insert(key).second) {
      cont.reset(std::make_shared<collection_proxy<typename CollectionType::value_type>>(resolver, std::vector<typename CollectionType::value_type>()));
    }

    auto obj = read_eager_object<value_type>();
    auto ptr = object_ptr_access::from_proxy(std::make_shared<object_proxy<value_type>>(object_resolver, obj));
    if (ptr.primary_key().is_valid() && eager_collection_ids_[key].insert(ptr.primary_key()).second) {
      cont.push_back(ptr);
    }
  }
}

template <class CollectionType>
void query_result_impl::on_has_many_to_many(const char *id, CollectionType &cont, const foreign_key_options &attr) {
  using value_type = typename CollectionType::value_type::value_type;
  join_columns_collector collector;
  const auto jc = collector.collect<typename CollectionType::value_type::value_type>();

  auto object_resolver = resolver_->resolver<value_type>();
  auto resolver = resolver_->joined_collection_resolver<typename CollectionType::value_type>(result_type_, jc.inverse_join_column);
  if (attr.fetch() == fetch_type::Lazy) {
    cont.reset(std::make_shared<collection_proxy<typename CollectionType::value_type>>(resolver, current_pk_));
  } else {
    const collection_composite_key key{result_type_, typeid(typename CollectionType::value_type), id};
    if (initialized_collections_.insert(key).second) {
      cont.reset(std::make_shared<collection_proxy<typename CollectionType::value_type>>(resolver, std::vector<typename CollectionType::value_type>()));
    }

    auto obj = read_eager_object<value_type>();
    auto ptr = object_ptr_access::from_proxy(std::make_shared<object_proxy<value_type>>(object_resolver, obj));
    if (ptr.primary_key().is_valid() && eager_collection_ids_[key].insert(ptr.primary_key()).second) {
      cont.push_back(ptr);
    }
  }
}

template<class Type>
bool query_result_impl::fetch(Type &obj) {
  initialized_collections_.clear();
  eager_collection_ids_.clear();

  bool first = true;
  do {
    auto fetched = reader_->fetch();
    if (fetched.is_error()) {
      throw error_exception(fetched.release_error());
    }
    if (!*fetched) {
      return !first;
    }
    last_pk_ = current_pk_;
    current_pk_ = discover_current_primary_key(obj);
    if (pk_has_changed()) {
      reader_->unshift();
      last_pk_.clear();
      current_pk_.clear();
      break;
    }
    first = false;
    type_stack_guard guard(type_stack_, typeid(Type));
    column_index_ = reader_->start_column_index();
    access::process(*this, obj);
  } while (last_pk_ == current_pk_);
  return true;
}
}

#endif //QUERY_QUERY_RESULT_IMPL_HPP
