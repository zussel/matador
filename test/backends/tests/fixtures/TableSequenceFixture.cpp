#include "TableSequenceFixture.hpp"

#include "matador/query/builder/query.hpp"
#include "matador/query/builder/builder.hpp"

#include "connection.hpp"

#include "catch2/catch_test_macros.hpp"

namespace matador::test {
TableSequenceFixture::TableSequenceFixture()
: db(connection::dns, 50) {
  REQUIRE(db.open());

  REQUIRE(query::create()
    .table(sequence_table_name)
    .columns({
      query::col("name", utils::basic_type::Varchar, 255),
      query::col("next_id", utils::basic_type::Int64)
    })
    .execute(db));
}

TableSequenceFixture::~TableSequenceFixture() {
  REQUIRE(query::drop()
    .table(sequence_table_name)
    .execute(db));
  REQUIRE(db.close());
}
}
