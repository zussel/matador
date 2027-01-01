#include "catch2/catch_test_macros.hpp"

#include "fixtures/SessionFixture.hpp"

#include "connection.hpp"

#include "matador/query/runtime/session.hpp"

#include "models/airplane.hpp"

using namespace matador;
using namespace matador::query;
using namespace matador::test;

TEST_CASE_METHOD(SessionFixture, "Test insert transaction", "[session][insert]") {
  const auto result = schema.attach<airplane>("airplanes")
  .and_then([this] { return manager.create(db); } );
  REQUIRE(result.is_ok());

  session ses({bus, test::connection::dns, 4}, schema);

  auto tx = ses.begin();

  auto plane = ses.insert(make_object<airplane>(1, "Boeing", "A380"));
  REQUIRE(plane.is_ok());

  auto tx_result = tx.commit();

  REQUIRE(tx_result.is_ok());
}