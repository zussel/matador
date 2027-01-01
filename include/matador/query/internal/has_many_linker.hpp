#ifndef MATADOR_HAS_MANY_LINKER_HPP
#define MATADOR_HAS_MANY_LINKER_HPP

#include "matador/query/internal/insert_visit_state.hpp"

namespace matador::query {
template < class ObjectType >
class has_many_linker {
public:
  has_many_linker(const object_ptr<ObjectType> &ptr,
                  std::string join_column,
                  insert_visit_state &state,
                  std::shared_ptr<void> owner)
  : ptr_(ptr)
  , join_column_(std::move(join_column))
  , state_(state)
  , owner_(std::move(owner)){}

  template<typename BaseType>
  static void on_base(const BaseType&) {}
  template < class PrimaryKeyType >
  static void on_primary_key(const char * /*id*/, PrimaryKeyType &, const primary_key_options& /*attr*/) {}
  static void on_revision(const char * /*id*/, uint64_t &/*rev*/) {}
  template<typename Type>
  static void on_attribute(const char * /*id*/, Type &, const column_options &/*attr*/) {}
  template<class Pointer>
  static void on_belongs_to(const char * /*id*/, Pointer &/*obj*/, const foreign_key_options &/*attr*/) {}
  void on_belongs_to(const char *id, object_ptr<ObjectType> &obj, const foreign_key_options &/*attr*/) {
    if (id != join_column_) {
      return;
    }

    auto *field = &obj;
    state_.undo_actions.emplace_back([field, previous = obj, owner = owner_]() {
      (void)owner;
      *field = previous;
    });
    obj = ptr_;
  }
  template<class Pointer>
  static void on_has_one(const char * /*id*/, Pointer &/*obj*/, const char * /*join_column*/, const foreign_key_options &/*attr*/) {}
  template<class CollectionType>
  static void on_has_many(const char * /*id*/, CollectionType &/*con*/, const char *, const foreign_key_options &/*attr*/, std::enable_if_t<!is_object_ptr<typename CollectionType::value_type>::value> * = nullptr) {}
  template<class Collection>
  static void on_has_many_to_many(const char * /*id*/, Collection &/*container*/, const char * /*join_column*/, const char * /*inverse_join_column*/, const foreign_key_options & ) {}
  template<class Collection>
  static void on_has_many_to_many(const char * /*id*/, Collection &/*container*/, const foreign_key_options & ) {}

private:
  object_ptr<ObjectType> ptr_;
  std::string join_column_;
  insert_visit_state &state_;
  std::shared_ptr<void> owner_;
};
}
#endif // MATADOR_HAS_MANY_LINKER_HPP
