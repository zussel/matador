#include "matador/query/runtime/connection.hpp"

#include "matador/query/dialect/dialect.hpp"
#include "matador/query/interface/connection_impl.hpp"
#include "matador/query/runtime/backend_provider.hpp"

#include <algorithm>
#include <utility>

namespace matador::query {

namespace {
class connection_statement_proxy final : public statement_proxy {
public:
  explicit connection_statement_proxy(std::unique_ptr<statement_impl> &&stmt)
      : statement_proxy(std::move(stmt)) {}

  result<execute_result, error> execute(value_writer &bindings) override {
    return statement_->execute(bindings);
  }
  result<std::unique_ptr<query_result_impl>, error>
  fetch(value_writer &bindings) override {
    return statement_->fetch(bindings);
  }
};

connection::logger_ptr normalize_logger(const connection::logger_ptr& logger) {
  return logger ? logger : null_logger;
}

std::shared_ptr<resolver_service> normalize_resolver(std::shared_ptr<resolver_service> resolver) {
  return resolver ? std::move(resolver) : std::make_shared<resolver_service>();
}

result<void, error> to_void_result(const result<execute_result, error> &result) {
  if (result.is_error()) {
    return failure(result.err());
  }

  return ok<void>();
}
} // namespace

void connection::connection_deleter::operator()(connection_impl *impl) const noexcept {
  if (!impl) {
    return;
  }

  try {
    const auto type = impl->info().type;
    backend_provider::instance().destroy_connection(type, impl);
  } catch (...) {
    // Deleters used by unique_ptr destructors must not throw.
  }
}

connection::connection(const connection_info &info, const size_t capacity, const logger_ptr& sql_logger)
: logger_(normalize_logger(sql_logger)) {
  connection_.reset(backend_provider::instance().create_connection(info.type, info));
  statement_cache_.capacity(capacity);
}

connection::connection(const connection_info &info,
                       std::shared_ptr<resolver_service> resolver,
                       const size_t capacity,
                       const logger_ptr& sql_logger)
: logger_(normalize_logger(sql_logger))
, resolver_service_(normalize_resolver(std::move(resolver))) {
  connection_.reset(backend_provider::instance().create_connection(info.type, info));
  statement_cache_.capacity(capacity);
}

connection::connection(const std::string &dns, const size_t capacity, const logger_ptr &sql_logger)
: connection(connection_info::parse(dns), capacity, sql_logger) {}

connection::connection(const std::string &dns,
                       const std::shared_ptr<resolver_service> &resolver,
                       const size_t capacity,
                       const logger_ptr &sql_logger)
: connection(connection_info::parse(dns), resolver, capacity, sql_logger) {}

connection::~connection() {
  if (!connection_) {
    return;
  }

  try {
    const auto open_result = connection_->is_open();
    if (open_result.is_ok() && *open_result) {
      const auto close_result = connection_->close();
      if (!close_result && logger_) {
        logger_->on_error(close_result.err());
      }
    }
  } catch (...) {
    // Destructors must not emit exceptions.
  }
}

result<void, error> connection::open() const {
  const auto res = is_open();
  if (res.is_error()) {
    return failure(res.err());
  }
  if (!*res) {
    logger_->on_connect();
    return connection_->open();
  }
  return ok<void>();
}

result<void, error> connection::close() const {
  const auto result = is_open();
  if (result.is_error()) {
    return failure(result.err());
  }

  if (*result) {
    logger_->on_close();
    return connection_->close();
  }

  return ok<void>();
}

result<bool, error> connection::is_open() const {
  return connection_->is_open();
}

const connection_info &connection::info() const {
  return connection_->info();
}

std::string connection::type() const {
  return connection_->info().type;
}

result<void, error> connection::begin() const {
  return to_void_result(execute({dialect().begin()}));
}

result<void, error> connection::commit() const {
  return to_void_result(execute({dialect().commit()}));
}

result<void, error> connection::rollback() const {
  return to_void_result(execute({dialect().rollback()}));
}

result<std::vector<column>, error>
connection::describe(const std::string &table_name) const {
  return connection_->describe(table_name);
}

result<bool, error> connection::exists(const std::string &schema_name,
                                                     const std::string &table_name) const {
  return connection_->exists(schema_name, table_name);
}

result<bool, error> connection::exists(const std::string &table_name) const {
  return connection_->exists(dialect().default_schema_name(), table_name);
}

result<bool, error>
connection::sequence_exists(const std::string &sequence_name) const {
  return connection_->sequence_exists(dialect().default_schema_name(), sequence_name);
}

static bool has_unknown_columns(const std::vector<column> &columns) {
  return std::any_of(std::begin(columns), std::end(columns),
                     [](const auto &col) { return col.type() == utils::basic_type::Unknown; });
}

result<std::unique_ptr<query_result_impl>, error> connection::fetch(const query_context &ctx) const {
  logger_->on_fetch(ctx.sql);
  return connection_->fetch(ctx);
}

result<execute_result, error> connection::execute(const query_context &ctx) const {
  logger_->on_execute(ctx.sql);
  return connection_->execute(ctx);
}

result<statement, error> connection::prepare(const query_context &ctx) const {
  logger_->on_prepare(ctx.sql);

  auto result = perform_prepare(ctx);
  if (!result) {
    return failure(result.err());
  }

  return ok(statement(std::make_shared<connection_statement_proxy>(result.release()), logger_));
}

result<statement, error> connection::prepare_cached(const query_context &ctx) {
  return statement_cache_.acquire(*this, ctx);
}

std::string connection::str(const query_context &ctx) const {
  return ctx.sql;
}

const class dialect &connection::dialect() const {
  return connection_->dialect();
}

std::shared_ptr<resolver_service> connection::resolver() const {
  return resolver_service_;
}

result<std::unique_ptr<statement_impl>, error>
connection::perform_prepare(const query_context &ctx) const {
  if (ctx.command != query_command::CreateTable &&
      (ctx.columns.empty() || has_unknown_columns(ctx.columns))) {
    if (const auto result = describe(ctx.table_name); result.is_ok()) {
      for (auto &col : ctx.columns) {
        const auto rit =
            std::find_if(std::begin(*result), std::end(*result), [&col, &ctx](const auto &value) {
              if (ctx.table_name.empty()) {
                return value.name() == col.name();
              }
              return value.name() == col.name() ||
                     ctx.table_name + "." + value.name() == col.name();
            });
        if (col.type() == utils::basic_type::Unknown && rit != result->end()) {
          std::ignore = const_cast<column&>(col).type(rit->type());
        }
      }
    }
  }

  auto result = connection_->prepare(ctx);
  if (!result) {
    return failure(result.err());
  }

  return ok(result.release());
}
} // namespace matador::query
