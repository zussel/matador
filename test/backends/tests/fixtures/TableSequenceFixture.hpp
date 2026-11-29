#ifndef MATADOR_TABLE_SEQUENCE_FIXTURE_HPP
#define MATADOR_TABLE_SEQUENCE_FIXTURE_HPP

#include "matador/query/runtime/connection.hpp"

namespace matador::test {
class TableSequenceFixture {
public:
  TableSequenceFixture();
  ~TableSequenceFixture();

protected:
  query::connection db;
  std::string sequence_table_name{"test_seq_table"};
};
}

#endif //MATADOR_TABLE_SEQUENCE_FIXTURE_HPP