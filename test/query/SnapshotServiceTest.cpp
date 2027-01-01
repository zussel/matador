#include <catch2/catch_test_macros.hpp>

#include "matador/query/internal/object_ptr_access.hpp"

#include "matador/query/mapping/snapshot_service.hpp"

#include "matador/query/relations/collection_resolver.hpp"

#include "../models/recipe.hpp"

namespace {
struct owning_string_data {
  std::string text;
  std::optional<std::string> optional_text;

  template<class Operator>
  void process(Operator &op) {
    matador::query::access::attribute(op, "text", text);
    matador::query::access::attribute(op, "optional_text", optional_text);
  }
};

struct unsupported_snapshot_data {
  std::unique_ptr<int> value{std::make_unique<int>(7)};

  template<class Operator>
  void process(Operator &op) {
    matador::query::access::attribute(op, "value", value);
  }
};

class counting_ingredient_resolver final
  : public matador::query::collection_resolver<matador::query::object_ptr<matador::test::ingredient>> {
public:
  counting_ingredient_resolver()
  : collection_resolver(typeid(matador::test::recipe), "ingredients") {}

  std::vector<value_type> resolve(const matador::query::identifier &) override {
    ++resolve_count;
    return {};
  }

  int resolve_count{};
};
}

using namespace matador::query;

TEST_CASE("Mapped snapshots restore transient fields and collection proxy state in place", "[query][binary_snapshot][unit]") {
  auto recipe_entity = std::make_shared<matador::test::recipe>(0U, "before");
  const object_ptr recipe(recipe_entity);
  const auto ingredient = matador::query::make_object<matador::test::ingredient>(0U, "salt");
  recipe.modify()->ingredients.push_back(ingredient);
  const auto original_proxy = recipe_entity->ingredients.proxy();
  const auto snapshot = detail::snapshot_service::capture(*recipe_entity);
  REQUIRE(snapshot.is_ok());

  recipe.modify()->name = "after";
  recipe.modify()->ingredients.push_back(matador::query::make_object<matador::test::ingredient>(0U, "pepper"));
  snapshot->restore();

  REQUIRE(recipe->name == "before");
  REQUIRE(recipe->ingredients.size() == 1);
  REQUIRE(recipe_entity->ingredients.proxy() == original_proxy);
  REQUIRE((*recipe->ingredients.begin()).get() == ingredient.get());
}

TEST_CASE("Mapped snapshot capture does not resolve an unloaded collection", "[query][binary_snapshot][unit]") {
  auto resolver = std::make_shared<counting_ingredient_resolver>();
  const auto recipe = std::make_shared<matador::test::recipe>(0U, "unloaded");
  using ingredient_ptr = object_ptr<matador::test::ingredient>;
  const auto proxy = std::make_shared<collection_proxy<ingredient_ptr>>(resolver, identifier(17U));
  recipe->ingredients.reset(proxy);

  const auto snapshot = detail::snapshot_service::capture(*recipe);
  REQUIRE(snapshot.is_ok());
  recipe->name = "changed";
  snapshot->restore();

  REQUIRE(recipe->name == "unloaded");
  REQUIRE(resolver->resolve_count == 0);
}
