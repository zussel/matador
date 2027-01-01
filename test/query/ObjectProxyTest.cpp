#include <catch2/catch_test_macros.hpp>

#include "matador/query/internal/object_ptr_access.hpp"
#include "matador/query/internal/session_change_tracker.hpp"
#include "matador/query/mapping/access.hpp"
#include "matador/query/relations/collection.hpp"
#include "matador/query/relations/object_cache.hpp"
#include "matador/query/relations/object_ptr.hpp"
#include "matador/query/relations/object_resolver.hpp"

#include <stdexcept>
#include <type_traits>
#include <utility>

namespace {
using namespace matador::query;

struct target {
  uint64_t id{};

  template<class Operator>
  void process(Operator &op) { access::primary_key(op, "id", id); }
};

class recording_resolver : public object_resolver<target> {
public:
  std::shared_ptr<target> resolve(const identifier &id) override {
    ++calls;
    last_id = id;
    return result;
  }

  int calls{};
  identifier last_id;
  std::shared_ptr<target> result;
};

std::shared_ptr<target> make_target(uint64_t id) {
  auto result = std::make_shared<target>();
  result->id = id;
  return result;
}

static_assert(std::is_same_v<decltype(std::declval<object_ptr<target>>().operator->()), const target *>);
static_assert(std::is_same_v<decltype(*std::declval<object_ptr<target>>()), const target &>);
static_assert(std::is_same_v<decltype(std::declval<object_ptr<target>>().get()), const target *>);
static_assert(std::is_same_v<decltype(std::declval<object_ptr<target>>().object()), std::shared_ptr<const target>>);
static_assert(std::is_same_v<decltype(std::declval<mutable_ptr<target>>().operator->()), target *>);
static_assert(std::is_same_v<decltype(*std::declval<mutable_ptr<target>>()), target &>);
static_assert(!std::is_copy_constructible_v<mutable_ptr<target>>);
static_assert(std::is_same_v<decltype(std::declval<const collection<int>&>().proxy()), std::shared_ptr<const abstract_collection_proxy<int>>>);

}

TEST_CASE("Owner lookup keeps target identity separate from owner identity", "[object-proxy]") {
  constexpr uint64_t owner_id = 7;
  constexpr uint64_t target_id = 42;
  auto resolver = std::make_shared<recording_resolver>();
  resolver->result = make_target(target_id);
  auto proxy = std::make_shared<object_proxy<target>>(resolver, identifier(owner_id), owner_id_lookup);
  object_ptr<target> pointer = object_ptr_access::from_proxy(proxy);
  auto copy = pointer;
  object_ptr owner_id_target(make_target(owner_id));

  REQUIRE_FALSE(pointer.has_primary_key());
  REQUIRE(pointer.primary_key().is_null());
  REQUIRE(pointer == copy);
  REQUIRE(pointer != owner_id_target);

  REQUIRE(pointer.object()->id == target_id);
  REQUIRE(pointer.primary_key() == identifier(target_id));
  REQUIRE(pointer != owner_id_target);
  REQUIRE(resolver->calls == 1);
  REQUIRE(resolver->last_id == identifier(owner_id));
}

TEST_CASE("Mutation handles permit transient edits and reject stale session handles", "[object-proxy][unit]") {
  object_ptr<target> pointer(make_target(1));
  auto transient_handle = pointer.modify();
  transient_handle->id = 2;
  REQUIRE(pointer->id == 2);

  auto tracker = std::make_shared<session_change_tracker>();
  auto result = object_ptr_access::associate_tracker(pointer, tracker);
  REQUIRE(result);
  auto session_handle = pointer.modify();
  tracker->invalidate_handles();
  REQUIRE_THROWS_AS(session_handle->id, std::logic_error);

  auto stale_proxy_handle = pointer.modify();
  object_ptr_access::proxy(pointer)->attach(make_target(3));
  REQUIRE_THROWS_AS(stale_proxy_handle->id, std::logic_error);
}

TEST_CASE("Mutation handles reject an expired session tracker", "[object-proxy][unit]") {
  object_ptr<target> pointer(make_target(4));
  auto tracker = std::make_shared<session_change_tracker>();
  auto result = object_ptr_access::associate_tracker(pointer, tracker);
  REQUIRE(result);
  tracker.reset();

  REQUIRE_THROWS_AS(pointer.modify(), std::logic_error);
}

TEST_CASE("Mutation handles resolve lazy objects and share tracking with aliases", "[object-proxy][unit]") {
  auto tracker = std::make_shared<session_change_tracker>();
  auto resolver = std::make_shared<recording_resolver>();
  resolver->change_tracker(tracker);
  resolver->result = make_target(8);
  auto pointer = object_ptr_access::from_proxy(
    std::make_shared<object_proxy<target>>(resolver, identifier(uint64_t{8})));
  auto alias = pointer;
  unsigned callbacks{};
  tracker->before_modify_handler_set([&](const auto &, const auto &, const auto &) { ++callbacks; });

  auto handle = alias.modify();
  REQUIRE(resolver->calls == 1);
  REQUIRE(callbacks == 1);
  handle->id = 9;
  REQUIRE(pointer->id == 9);
  object_ptr_access::detach_tracker(pointer);
  REQUIRE_THROWS_AS(handle->id, std::logic_error);
}

TEST_CASE("Mutation handles reject invalid objects and failed tracker callbacks", "[object-proxy][unit]") {
  object_ptr<target> empty(nullobj);
  REQUIRE_THROWS_AS(empty.modify(), std::runtime_error);

  auto pointer = object_ptr<target>(make_target(6));
  auto tracker = std::make_shared<session_change_tracker>();
  auto result = object_ptr_access::associate_tracker(pointer, tracker);
  REQUIRE(result);
  tracker->before_modify_handler_set([](const auto &, const auto &, const auto &) {
    throw std::logic_error("capture failed");
  });
  REQUIRE_THROWS_AS(pointer.modify(), std::logic_error);
  REQUIRE(pointer->id == 6);

  pointer.change_state(object_state::Removed);
  REQUIRE_THROWS_AS(pointer.modify(), std::runtime_error);
}


TEST_CASE("Owner lookup misses do not invent a target key and can be reattached", "[object-proxy]") {
  constexpr uint64_t owner_id = 11;
  constexpr uint64_t target_id = 31;
  auto resolver = std::make_shared<recording_resolver>();
  auto proxy = std::make_shared<object_proxy<target>>(resolver, identifier(owner_id), owner_id_lookup);

  REQUIRE(proxy->object() == nullptr);
  REQUIRE(proxy->primary_key().is_null());
  REQUIRE_FALSE(proxy->empty());
  REQUIRE(resolver->last_id == identifier(owner_id));

  resolver->result = make_target(target_id);
  proxy->attach(nullptr);
  REQUIRE(proxy->object()->id == target_id);
  REQUIRE(proxy->primary_key() == identifier(target_id));
  REQUIRE(resolver->calls == 2);

  proxy->attach(make_target(55));
  REQUIRE(proxy->primary_key() == identifier(uint64_t{55}));
  proxy->attach(nullptr);
  REQUIRE(proxy->primary_key().is_null());
  REQUIRE(proxy->object()->id == target_id);
  REQUIRE(proxy->primary_key() == identifier(target_id));
  REQUIRE(resolver->last_id == identifier(owner_id));
}

TEST_CASE("Expired owner resolver leaves target identity unknown", "[object-proxy]") {
  std::shared_ptr<object_proxy<target>> proxy;
  {
    auto resolver = std::make_shared<recording_resolver>();
    proxy = std::make_shared<object_proxy<target>>(resolver, identifier(uint64_t{19}), owner_id_lookup);
  }

  REQUIRE(proxy->empty());
  REQUIRE(proxy->object() == nullptr);
  REQUIRE(proxy->primary_key().is_null());
}

TEST_CASE("Eager owner lookup retains its owner ID after detaching the loaded target", "[object-proxy]") {
  constexpr uint64_t owner_id = 23;
  constexpr uint64_t target_id = 46;
  auto resolver = std::make_shared<recording_resolver>();
  resolver->result = make_target(target_id);
  auto proxy = std::make_shared<object_proxy<target>>(
    resolver, make_target(target_id), identifier(owner_id), owner_id_lookup);

  REQUIRE(proxy->primary_key() == identifier(target_id));
  proxy->attach(nullptr);
  REQUIRE(proxy->primary_key().is_null());
  REQUIRE(proxy->object()->id == target_id);
  REQUIRE(resolver->calls == 1);
  REQUIRE(resolver->last_id == identifier(owner_id));
}

TEST_CASE("Cache import rebinds owner lookup to the target primary key", "[object-proxy]") {
  constexpr uint64_t owner_id = 29;
  constexpr uint64_t target_id = 58;
  auto proxy = std::make_shared<object_proxy<target>>(
    std::weak_ptr<object_resolver<target>>{}, identifier(owner_id), owner_id_lookup);
  auto resolver = std::make_shared<recording_resolver>();
  resolver->result = make_target(target_id);
  matador::utils::message_bus bus;
  object_cache cache(bus);

  REQUIRE(cache.import(identifier(target_id), proxy, resolver));
  REQUIRE(proxy->primary_key() == identifier(target_id));
  REQUIRE(cache.acquire_proxy<target>(identifier(target_id), resolver) == proxy);
  REQUIRE(proxy->object()->id == target_id);
  REQUIRE(resolver->calls == 1);
  REQUIRE(resolver->last_id == identifier(target_id));
}