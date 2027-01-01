#include "matador/query/internal/session_change_tracker.hpp"
#include "matador/query/relations/object_cache.hpp"
#include "matador/query/resolver_service.hpp"

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <stdexcept>

using namespace matador::query;

struct enlistment_test_entity {
  template<class Operator>
  void process(Operator &) {}
};

TEST_CASE("Cache rejects an imported proxy that conflicts with a live entity", "[unit][session-enlistment]") {
  matador::utils::message_bus bus;
  object_cache cache(bus);
  object_cache other_cache(bus);
  const identifier id{1};
  auto existing = std::make_shared<enlistment_test_entity>();
  auto incoming = std::make_shared<enlistment_test_entity>();
  std::weak_ptr<object_resolver<enlistment_test_entity>> resolver;

  cache.attach_entity<enlistment_test_entity>(id, existing);
  auto proxy = other_cache.acquire_proxy<enlistment_test_entity>(id, resolver);
  proxy->attach(incoming);

  REQUIRE_FALSE(cache.import<enlistment_test_entity>(id, proxy, resolver));
  REQUIRE(cache.get_entity<enlistment_test_entity>(id) == existing);
  REQUIRE(object_ptr_access::object(proxy) == incoming);
}

TEST_CASE("Cache accepts an imported proxy for its existing entity", "[unit][session-enlistment]") {
  matador::utils::message_bus bus;
  object_cache cache(bus);
  object_cache other_cache(bus);
  const identifier id{1};
  auto entity = std::make_shared<enlistment_test_entity>();
  std::weak_ptr<object_resolver<enlistment_test_entity>> resolver;

  cache.attach_entity<enlistment_test_entity>(id, entity);
  auto proxy = other_cache.acquire_proxy<enlistment_test_entity>(id, resolver);
  proxy->attach(entity);

  REQUIRE(cache.import<enlistment_test_entity>(id, proxy, resolver));
  REQUIRE(cache.get_entity<enlistment_test_entity>(id) == entity);
  REQUIRE(cache.acquire_proxy<enlistment_test_entity>(id, resolver) == proxy);
}

TEST_CASE("Resolver service rejects a different live session tracker", "[unit][session-enlistment]") {
  resolver_service service;
  auto first = std::make_shared<session_change_tracker>();
  auto second = std::make_shared<session_change_tracker>();
  service.change_tracker(first);

  REQUIRE_THROWS_AS(service.change_tracker(second), std::logic_error);
  REQUIRE(service.change_tracker() == first);
  REQUIRE_NOTHROW(service.change_tracker(first));
  REQUIRE_THROWS_AS(service.change_tracker({}), std::logic_error);
  REQUIRE(service.change_tracker() == first);
  first.reset();
  REQUIRE_NOTHROW(service.change_tracker(second));
  REQUIRE(service.change_tracker() == second);
}