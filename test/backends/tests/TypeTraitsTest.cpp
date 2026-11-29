#include <catch2/catch_test_macros.hpp>

#include "ColorEnumTraits.hpp"

#include "matador/query/schema/table_generator.hpp"

#include "matador/query/runtime/connection.hpp"

#include "matador/query/meta_table_macro.hpp"
#include "matador/query/builder/query.hpp"

#include "fixtures/QueryFixture.hpp"

#include "models/location.hpp"

META_TABLE(locations, LOCATION, id, name, coordinate_x, coordinate_y, coordinate_z, color)

using namespace matador::query;
using namespace matador::query::meta;
using namespace matador::test;

TEST_CASE_METHOD(QueryFixture, "Special handling of attributes with type traits", "[typetraits]") {
  const auto result = repo.attach<location>("locations").and_then([this] {
    return manager.create(db);
  });
  REQUIRE(result.is_ok());

  SECTION("Insert and select with direct execution") {
    location loc{1, "center", {1, 2, 3}, Color::Black};

    auto res = insert()
      .into(LOCATION, LOCATION)
      .values(loc)
      .execute(db);
    REQUIRE(res.is_ok());
    REQUIRE(res->affected_rows == 1);

    auto fetch_result = select(LOCATION)
      .from(LOCATION)
      .fetch_one<location>(db);

    REQUIRE(fetch_result.is_ok());
    REQUIRE((*fetch_result)->name == "center");
    REQUIRE((*fetch_result)->color == Color::Black);
    REQUIRE((*fetch_result)->coord.x == 1);
    REQUIRE((*fetch_result)->coord.y == 2);
    REQUIRE((*fetch_result)->coord.z == 3);
  }

  SECTION("Insert and select with prepared statement") {
    location loc{1, "center", {1, 2, 3}, Color::Black};

    auto stmt = insert()
      .into(LOCATION, LOCATION)
      .values(placeholders<location>())
      .prepare(db);
    REQUIRE(stmt);
    auto res = stmt->bind(loc)
      .execute();
    REQUIRE(res.is_ok());
    REQUIRE(res->affected_rows == 1);

    auto fetch_result = select(LOCATION)
      .from(LOCATION)
      .fetch_one<location>(db);

    REQUIRE(fetch_result.is_ok());
    REQUIRE((*fetch_result)->name == "center");
    REQUIRE((*fetch_result)->color == Color::Black);
    REQUIRE((*fetch_result)->coord.x == 1);
    REQUIRE((*fetch_result)->coord.y == 2);
    REQUIRE((*fetch_result)->coord.z == 3);
  }
}