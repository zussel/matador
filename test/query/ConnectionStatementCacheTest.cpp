#include <catch2/catch_test_macros.hpp>

#include "matador/query/runtime/backend_provider.hpp"
#include "matador/query/runtime/connection_pool.hpp"
#include "matador/query/interface/connection_impl.hpp"

#include "backend/test_backend_service.hpp"

using namespace matador::test;
using namespace matador::query;

namespace {
query_context make_ctx(const std::string &sql) {
  query_context ctx;
  ctx.sql = sql;
  ctx.sql_hash = std::hash<std::string>{}(sql);
  return ctx;
}
}

TEST_CASE("Connection statement cache reuses statements per connection", "[statement][cache][unit]") {
  backend_provider::instance().register_backend("noop", std::make_unique<orm::test_backend_service>());

  connection_pool pool("noop://noop.db", 2, 50);
  auto conn = pool.acquire();
  REQUIRE(conn.valid());

  const auto first = conn->prepare_cached(make_ctx("SELECT * FROM person"));
  REQUIRE(first.is_ok());
  const auto again = conn->prepare_cached(make_ctx("SELECT * FROM person"));
  REQUIRE(again.is_ok());

  REQUIRE(conn.id().has_value());
  REQUIRE(first->sql() == again->sql());
}

TEST_CASE("Connection statement cache evicts least recently used", "[statement][cache][unit]") {
  backend_provider::instance().register_backend("noop", std::make_unique<orm::test_backend_service>());

  connection_statement_cache cache(2);
  connection_pool pool("noop://noop.db", 1, 50);
  auto conn = pool.acquire();
  REQUIRE(conn.valid());

  REQUIRE(cache.acquire(*conn, make_ctx("SELECT 1")).is_ok());
  REQUIRE(cache.acquire(*conn, make_ctx("SELECT 2")).is_ok());
  REQUIRE(cache.size() == 2);
  REQUIRE(cache.acquire(*conn, make_ctx("SELECT 1")).is_ok());
  REQUIRE(cache.acquire(*conn, make_ctx("SELECT 3")).is_ok());
  REQUIRE(cache.size() == 2);

  cache.clear();
  REQUIRE(cache.empty());
}
