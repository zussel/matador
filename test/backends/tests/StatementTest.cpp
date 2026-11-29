#include <catch2/catch_test_macros.hpp>

#include "matador/query/schema/table_generator.hpp"

#include "matador/query/runtime/connection.hpp"

#include "matador/query/criteria.hpp"
#include "matador/query/mapping/generators.hpp"
#include "matador/query/builder/query.hpp"

#include "matador/query/relations/object_ptr.hpp"

#include "fixtures/QueryFixture.hpp"

#include "models/airplane.hpp"
#include "models/model_metas.hpp"

using namespace matador::query;
using namespace matador::test;
using namespace matador::query::meta;

namespace {
class StatementTestFixture : public QueryFixture {
public:
  StatementTestFixture() {
    REQUIRE(repo.attach<airplane>("airplanes")
      .and_then([this] { return manager.create(db); }));
    // repo.initialize(db);
  }

protected:
  std::vector<airplane> planes{{1, "Airbus", "A380"}, {2, "Boeing", "707"}, {3, "Boeing", "747"}};
};
} // namespace

TEST_CASE_METHOD(StatementTestFixture, "Create prepared statement", "[statement]") {
  using namespace matador::utils;
  SECTION("Insert with prepared statement and placeholder") {
    auto stmt = insert()
    .into(AIRPLANE, {AIRPLANE.id, AIRPLANE.brand, AIRPLANE.model})
    .values(matador::query::placeholders<airplane>())
    .prepare(db);
    REQUIRE(stmt.is_ok());

    for (const auto &plane: planes) {
      auto res = stmt->bind(plane).execute();
      REQUIRE(res.is_ok());
      REQUIRE(res->affected_rows == 1);
      stmt->reset();
    }

    auto result = select({AIRPLANE.id, AIRPLANE.brand, AIRPLANE.model})
      .from(AIRPLANE)
      .fetch_all<airplane>(db);

    REQUIRE(result.is_ok());
    size_t index{0};
    for (const auto &i: *result) {
      REQUIRE(i->id == planes[index].id);
      REQUIRE(i->brand == planes[index].brand);
      REQUIRE(i->model == planes[index++].model);
    }
  }

  SECTION("Select with prepared statement") {
    for (const auto &plane: planes) {
      auto res = insert()
        .into(AIRPLANE, {AIRPLANE.id, AIRPLANE.brand, AIRPLANE.model})
        .values(plane)
        .execute(db);
      REQUIRE(res.is_ok());
      REQUIRE(res->affected_rows == 1);
    }

    auto stmt = select({AIRPLANE.id, AIRPLANE.brand, AIRPLANE.model})
      .from(AIRPLANE)
      .where(AIRPLANE.brand == _)
      .prepare(db);
    REQUIRE(stmt.is_ok());

    auto result = stmt->bind(0, "Airbus")
      .fetch<airplane>();

    REQUIRE(result.is_ok());
    for (const auto &i: *result) {
      REQUIRE(i->id == planes[0].id);
      REQUIRE(i->brand == planes[0].brand);
      REQUIRE(i->model == planes[0].model);
    }

    stmt->reset();

    result = stmt->bind(0, "Boeing")
      .fetch<airplane>();

    size_t index{1};
    REQUIRE(result.is_ok());
    for (const auto &i: *result) {
      REQUIRE(i->id == planes[index].id);
      REQUIRE(i->brand == planes[index].brand);
      REQUIRE(i->model == planes[index++].model);
    }
  }
}