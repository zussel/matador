#ifndef MATADOR_INSERT_QUERY_BUILDER_HPP
#define MATADOR_INSERT_QUERY_BUILDER_HPP

#include "matador/query/builder/query_builder_utils.hpp"

#include "matador/query/intermediates/executable_query.hpp"

#include "matador/query/internal/execute_step.hpp"
#include "matador/query/internal/has_many_linker.hpp"
#include "matador/query/internal/insert_step.hpp"
#include "matador/query/internal/insert_visit_state.hpp"
#include "matador/query/internal/query_contexts.hpp"

#include "matador/query/model/many_to_many_relation.hpp"

#include "matador/query/relations/collection.hpp"
#include "matador/query/relations/object_ptr.hpp"

#include "matador/query/schema/basic_schema.hpp"

#include "matador/utils/error_exception.hpp"

namespace matador::query {
template < typename ObjectType >
class insert_step_processor {
public:
  explicit insert_step_processor(query_builder_context &ctx, insert_visit_state &visit_state)
  : ctx_{ctx}
  , visit_state_{visit_state}
  {}

  result<void, error> build(object_ptr<ObjectType> ptr, const bool as_relation_step = false) {
    if (!ptr) {
      return failure(error{error_code::InvalidObject, "Object is null"});
    }
    ptr_ = ptr;
    visit_state_.track(ptr_);

    const auto key = make_entity_visit_key<ObjectType>(*ptr_);
    const auto *entity = object_ptr_access::object(ptr_).get();
    const auto proxy = object_ptr_access::proxy(ptr_).get();
    if (ctx_.visited_.find(key) != ctx_.visited_.end()) {
      for (const auto &visited : visit_state_.entities) {
        if (visited.key == key && (visited.entity != entity || visited.proxy != proxy)) {
          return failure(error{error_code::InvalidObject, "Multiple proxies or entities have the same identity"});
        }
      }
      return ok<void>();
    }
    ctx_.visited_.insert(key);
    visit_state_.entities.push_back({key, entity, proxy});

    const auto it = ctx_.schema_.find(typeid(ObjectType));
    if (it == ctx_.schema_.end()) {
      return failure(error{error_code::UnknownType, "Unknown type"});
    }

    // 1) Traverse relations first => dependencies will be inserted before this object
    try {
      access::process(*this, *ptr_);
    } catch (const error_exception &ex) {
      return failure(ex.error());
    }

    // 2) Build INSERT for this object
    const auto &info = it->info();
    if (!info.has_primary_key() || it->info().pk_generator().type() == generator_type::None) {
      return failure(error{error_code::MissingPrimaryKey, "Type " + info.name() + " has no primary key"});
    }
    const auto cit = ctx_.contexts_by_type_.find(it->info().type_index());
    if (cit == ctx_.contexts_by_type_.end()) {
      return failure(error{error_code::UnknownType, "Unknown type"});
    }

    auto step = create_insert_step(cit->second.insert, *it);
    if (as_relation_step) {
      ctx_.relation_steps_.push_back(std::move(step));
    } else {
      ctx_.steps_.push_back(std::move(step));
    }

    ptr_.reset();

    return ok<void>();
  }

  template < class PrimaryKeyType >
  static void on_primary_key(const char * /*id*/, PrimaryKeyType &, const primary_key_options& /*attr*/) {}
  static void on_revision(const char * /*id*/, uint64_t &/*rev*/) {}
  template<typename Type>
  static void on_attribute(const char * /*id*/, Type &, const column_options &/*attr*/) {}

  template<class Pointer>
  void on_belongs_to(const char * /*id*/, Pointer &obj, const foreign_key_options &attr) {
    on_foreign_object(obj, attr);
  }

  template<class Pointer>
  void on_has_one(const char * /*id*/, Pointer &obj, const char * /*join_column*/, const foreign_key_options &attr) {
    on_foreign_object(obj, attr);
  }

  template<class CollectionType>
  void on_has_many(const char * /*id*/,
                   collection<object_ptr<CollectionType>> &objects,
                   const char *join_column,
                   const foreign_key_options &attr) {
    if (join_column == nullptr) {
      return;
    }
    if (!attr.cascade().has(cascade_type::Insert)) {
      return;
    }

    insert_step_processor<CollectionType> processor{ctx_, visit_state_};
    for (auto &obj : objects) {
      if (!obj) {
        continue;
      }

      if (obj.is_transient()) {
        auto result = processor.build(obj, true);
        if (!result) {
          throw error_exception(result.release_error());
        }
      }

      auto owner = object_ptr_access::object(obj);
      has_many_linker<ObjectType> linker(ptr_, join_column, visit_state_, owner);
      access::process(linker, *obj);
    }
  }

  template<class CollectionType>
  void on_has_many(const char *id,
                   collection<CollectionType> &objects,
                   const char *join_column,
                   const foreign_key_options &attr) {
    if (id == nullptr || join_column == nullptr) {
      return;
    }
    if (!attr.cascade().has(cascade_type::Insert)) {
      return;
    }

    const auto it = ctx_.schema_.find(std::string{id});
    if (it == ctx_.schema_.end()) {
      throw error_exception(error_code::UnknownType, "Unknown type " + std::string{id});
    }

    using relation_value_type = many_to_relation<ObjectType, CollectionType>;
    if (std::type_index(typeid(relation_value_type)) != it->info().type_index()) {
      throw error_exception(error_code::InvalidRelationType, "Invalid relation type");
    }

    const auto cit = ctx_.contexts_by_type_.find(it->info().type_index());
    if (cit == ctx_.contexts_by_type_.end()) {
      throw error_exception(error_code::UnknownType, "Unknown type" + std::string{id});
    }

    for (auto &obj : objects) {
      auto rel = make_object<relation_value_type>(join_column, "value", ptr_, obj);

      ctx_.relation_steps_.push_back(std::make_unique<insert_step_relation<relation_value_type>>(cit->second.insert, rel));
    }
  }

  template<class ForeignType>
  void on_has_many_to_many(const char *id,
                           collection<object_ptr<ForeignType>> &objects,
                           const char *join_column,
                           const char *inverse_join_column,
                           const foreign_key_options &attr) {
    if (id == nullptr || join_column == nullptr || inverse_join_column == nullptr) {
      return;
    }

    using relation_value_type = many_to_many_relation<ObjectType, ForeignType>;
    const std::type_index foreign_type{typeid(ForeignType)};
    const std::type_index local_type{typeid(ObjectType)};
    insert_many_to_many_relations<relation_value_type>(
      id,
      objects,
      attr,
      [foreign_type, local_type](const char* relation_name) -> processing_many_to_many_key {
        return {std::string{relation_name}, local_type, foreign_type};
      },
      [this, join_column, inverse_join_column](const auto &obj) {
        return make_object<relation_value_type>(inverse_join_column, join_column, ptr_, obj);
      });
  }

  template<class ForeignType>
  void on_has_many_to_many(const char *id, collection<object_ptr<ForeignType>> &objects, const foreign_key_options &attr) {
    if (id == nullptr) {
      return;
    }

    join_columns_collector collector;
    auto join_columns = collector.collect<ForeignType>();
    if (join_columns.join_column.empty() || join_columns.inverse_join_column.empty()) {
      return;
    }

    using relation_value_type = many_to_many_relation<ForeignType, ObjectType>;
    const std::type_index foreign_type{typeid(ForeignType)};
    const std::type_index local_type{typeid(ObjectType)};
    insert_many_to_many_relations<relation_value_type>(
      id,
      objects,
      attr,
      [foreign_type, local_type](const char* relation_name) -> processing_many_to_many_key {
        return {std::string{relation_name}, foreign_type, local_type};
      },
      [this, join_columns = std::move(join_columns)](const auto &obj) {
        return make_object<relation_value_type>(join_columns.join_column, join_columns.inverse_join_column, obj, ptr_);
      });
  }

private:
  template<class PointerType>
  void on_foreign_object(object_ptr<PointerType> &obj, const foreign_key_options &attr) {
    if (!attr.cascade().has(cascade_type::Insert) || !obj || !obj.is_transient()) {
      return;
    }

    insert_step_processor<PointerType> processor{ctx_, visit_state_};

    auto result = processor.build(obj);
    if (!result) {
      throw error_exception(result.release_error());
    }
  }

  template<class LocalType, class ForeignType, class RelationKeyFactory, class RelationFactory>
  void insert_many_to_many_relations(const char *id,
                                     collection<object_ptr<ForeignType>> &objects,
                                     const foreign_key_options &attr,
                                     RelationKeyFactory make_relation_key,
                                     RelationFactory make_relation) {
    if (!attr.cascade().has(cascade_type::Insert)) {
      return;
    }

    const auto key = make_relation_key(id);
    if (ctx_.processing_many_to_many_relations_.find(key) != ctx_.processing_many_to_many_relations_.end()) {
      return;
    }

    const auto it = ctx_.schema_.find(std::string{id});
    if (it == ctx_.schema_.end()) {
      throw error_exception(error_code::UnknownType, "Unknown type for relation " + std::string{id});
    }

    if (std::type_index(typeid(LocalType)) != it->info().type_index()) {
      throw error_exception(error_code::InvalidRelationType, "Invalid relation type for " + std::string{id});
    }

    const auto cit = ctx_.contexts_by_type_.find(it->info().type_index());
    if (cit == ctx_.contexts_by_type_.end()) {
      throw error_exception(error_code::UnknownType, "No query contexts for type " + it->name());
    }

    std::ignore = ctx_.processing_many_to_many_relations_.insert(key);
    std::vector<std::unique_ptr<execute_step>> insert_relation_steps;
    insert_step_processor<ForeignType> processor(ctx_, visit_state_);
    for (auto &obj : objects) {
      if (!obj) {
        continue;
      }

      if (obj.is_transient()) {
        auto result = processor.build(obj, true);
        if (!result) {
          throw error_exception(result.release_error());
        };
      }

      auto rel = make_relation(obj);

      insert_relation_steps.push_back(std::make_unique<insert_step_relation<LocalType>>(cit->second.insert, rel));
    }
    ctx_.relation_steps_.insert(
      ctx_.relation_steps_.end(),
      std::make_move_iterator(insert_relation_steps.begin()),
      std::make_move_iterator(insert_relation_steps.end()));
    ctx_.processing_many_to_many_relations_.erase(key);
  }

  std::unique_ptr<execute_step> create_insert_step(const query_context& query_ctx, const schema_node& node) {
    if (node.info().pk_generator().type() == generator_type::Manual) {
      return std::make_unique<insert_step_pk_manual<ObjectType>>(query_ctx, ptr_);
    }
    if (node.info().pk_generator().type() == generator_type::Identity) {
      return std::make_unique<insert_step_pk_identity<ObjectType>>(query_ctx, ptr_, node.info().primary_key_attribute()->name());
    }
    return std::make_unique<insert_step_pk_generated<ObjectType>>(query_ctx, ptr_, node.info().pk_generator());
  }

private:
  query_builder_context& ctx_;
  insert_visit_state& visit_state_;
  object_ptr<ObjectType> ptr_;
};

template<class ObjectType>
class insert_query_builder {
public:
  explicit insert_query_builder(const basic_schema &schema, const std::unordered_map<std::type_index, query_contexts> &contexts_by_type)
  : schema_(schema)
  , contexts_by_type_(contexts_by_type)
  {}

  result<std::vector<std::unique_ptr<execute_step>>, error> build(const object_ptr<ObjectType> &ptr) {
    visit_state_ = {};
    build_succeeded_ = false;
    if (const auto it = schema_.find(typeid(ObjectType)); it == schema_.end()) {
      return failure(error{error_code::UnknownType, "Unknown type for insert query"});
    }

    query_builder_context ctx{schema_, contexts_by_type_};
    insert_step_processor<ObjectType> processor{ctx, visit_state_};

    try {
      const auto result = processor.build(ptr);
      if (!result) {
        visit_state_.rollback_mutations();
        visit_state_ = {};
        return failure(result.err());
      }

      // relation inserts must run after all entity inserts were collected
      for (auto &s : ctx.relation_steps_) {
        ctx.steps_.push_back(std::move(s));
      }
      ctx.relation_steps_.clear();
    } catch (...) {
      visit_state_.rollback_mutations();
      throw;
    }

    build_succeeded_ = true;
    return ok(std::move(ctx.steps_));
  }

  result<void, error> associate_tracker(const std::shared_ptr<change_tracker> &tracker) {
    if (!build_succeeded_) {
      return failure(error{error_code::Failure, "Cannot associate trackers before a successful insert graph build"});
    }

    return visit_state_.associate(tracker);
  }

  void rollback_tracker_association() noexcept {
    visit_state_.rollback_association();
  }

  void commit_tracker_association() noexcept {
    visit_state_.commit_association();
  }

  void rollback_builder_mutations() noexcept {
    visit_state_.rollback_mutations();
  }

  std::vector<std::function<void()>> &undo_actions() noexcept {
    return visit_state_.undo_actions;
  }

private:
  const basic_schema &schema_;
  const std::unordered_map<std::type_index, query_contexts> &contexts_by_type_;
  insert_visit_state visit_state_;
  bool build_succeeded_{};
};
}
#endif //MATADOR_INSERT_QUERY_BUILDER_HPP