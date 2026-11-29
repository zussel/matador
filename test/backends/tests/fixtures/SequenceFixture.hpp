#ifndef MATADOR_SEQUENCE_FIXTURE_HPP
#define MATADOR_SEQUENCE_FIXTURE_HPP

#include "matador/query/runtime/connection.hpp"

#include <stack>

namespace matador::test {
class SequenceFixture {
public:
  SequenceFixture();
  ~SequenceFixture();

  void check_sequence_exists(const std::string &sequence_name) const;
  void check_sequence_not_exists(const std::string &sequence_name) const;

protected:
  query::connection db;
  std::stack <std::string> sequences_to_drop;

private:
  void drop_sequence_if_exists(const std::string &sequence_name) const;
};
}

#endif //MATADOR_SEQUENCE_FIXTURE_HPP