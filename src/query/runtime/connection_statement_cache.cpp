#include "matador/query/runtime/connection_statement_cache.hpp"

#include "matador/query/runtime/connection.hpp"

namespace matador::query {

connection_statement_cache::connection_statement_cache(const size_t max_size)
: max_size_(max_size == 0 ? 1 : max_size) {}

result<statement, error> connection_statement_cache::acquire(connection &conn, const query_context &ctx) {
  if (const auto it = map_.find(ctx.sql_hash); it != map_.end()) {
    usage_list_.splice(usage_list_.begin(), usage_list_, it->second.position);
    return ok(it->second.stmt);
  }

  auto stmt = conn.prepare(ctx);
  if (!stmt.is_ok()) {
    return failure(stmt.err());
  }

  if (map_.size() >= max_size_) {
    map_.erase(usage_list_.back());
    usage_list_.pop_back();
  }

  usage_list_.push_front(ctx.sql_hash);
  const auto it = map_.insert({ctx.sql_hash, entry{*stmt, usage_list_.begin()}}).first;
  return ok(it->second.stmt);
}

void connection_statement_cache::clear() {
  map_.clear();
  usage_list_.clear();
}

size_t connection_statement_cache::size() const {
  return map_.size();
}

size_t connection_statement_cache::capacity() const {
  return max_size_;
}

void connection_statement_cache::capacity(const size_t max_size) {
  max_size_ = max_size == 0 ? 1 : max_size;
  while (map_.size() > max_size_) {
    map_.erase(usage_list_.back());
    usage_list_.pop_back();
  }
}

bool connection_statement_cache::empty() const {
  return map_.empty();
}

}
