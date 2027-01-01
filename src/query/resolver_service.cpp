#include "matador/query/resolver_service.hpp"

#include <iostream>

namespace matador::query {
void resolver_service::change_tracker(std::weak_ptr<query::change_tracker> tracker) {
  if (const auto current = change_tracker_.lock(); current && current != tracker.lock()) {
    throw std::logic_error("Resolver service is already owned by another session");
  }
  change_tracker_ = std::move(tracker);
}

std::shared_ptr<class change_tracker> resolver_service::change_tracker() const {
  return change_tracker_.lock();
}

void resolver_service::register_object_resolver(std::shared_ptr<abstract_resolver>&& resolver) {
  if (const auto tracker = change_tracker_.lock()) {
    resolver->change_tracker(tracker);
  }
  object_resolver_factory_.register_object_resolver(std::move(resolver));
}

void resolver_service::register_collection_resolver(std::shared_ptr<abstract_joined_resolver>&& resolver) {
  if (const auto tracker = change_tracker_.lock()) {
    resolver->change_tracker(tracker);
  }
  joined_collection_resolver_factory_.register_collection_resolver(std::move(resolver));
}

void resolver_service::register_joined_object_resolver(std::shared_ptr<abstract_resolver>&& resolver, const std::type_index& root_type, const std::string& join_column) {
  if (const auto tracker = change_tracker_.lock()) {
    resolver->change_tracker(tracker);
  }
  joined_object_resolver_factory_.register_joined_object_resolver(std::move(resolver), root_type, join_column);
}
}