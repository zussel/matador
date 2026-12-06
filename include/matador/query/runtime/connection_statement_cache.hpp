#ifndef QUERY_CONNECTION_STATEMENT_CACHE_HPP
#define QUERY_CONNECTION_STATEMENT_CACHE_HPP

#include "matador/query/runtime/statement.hpp"

#include "matador/utils/error.hpp"
#include "matador/utils/result.hpp"

#include <list>
#include <unordered_map>

namespace matador::query {

class connection;
struct query_context;

/**
 * LRU cache of prepared statements owned by exactly one connection.
 *
 * The cache is only accessed by the holder of the connection lease
 * (see connection_pool), therefore it needs no synchronization.
 * Statements are prepared on the connection passed to acquire().
 */
class connection_statement_cache final {
public:
  explicit connection_statement_cache(size_t max_size = 50);

  [[nodiscard]] result<statement, error> acquire(connection &conn, const query_context &ctx);

  void clear();

  [[nodiscard]] size_t size() const;
  [[nodiscard]] size_t capacity() const;
  void capacity(size_t max_size);
  [[nodiscard]] bool empty() const;

private:
  struct entry {
    statement stmt;
    std::list<size_t>::iterator position;
  };

  size_t max_size_{};
  std::list<size_t> usage_list_; // front = most recently used
  std::unordered_map<size_t, entry> map_;
};

}

#endif //QUERY_CONNECTION_STATEMENT_CACHE_HPP
