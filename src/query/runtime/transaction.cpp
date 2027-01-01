#include "matador/query/runtime/transaction.hpp"

#include "matador/query/runtime/error_code.hpp"
#include "matador/query/runtime/session.hpp"

namespace matador::query {

transaction::transaction(session &ses, const std::shared_ptr<transaction_context>& context)
: session_(ses)
, context_(context) {
  session_.tracker_->begin_transaction(
    [context](const void *identity, change_tracker::snapshot_restore restore) {
      return context->add_snapshot(identity, std::move(restore));
    },
    [context](const void *identity) {
      context->remove_snapshot(identity);
    });
}

transaction::~transaction() {
  if (context_->active_) {
    std::ignore = rollback();
  }
}

bool transaction::active() const {
  return context_->active_;
}

void transaction::transaction_context::add_insert_steps(std::vector<std::unique_ptr<execute_step>> steps) {
  insert_steps_.insert(
    insert_steps_.end(),
    std::make_move_iterator(steps.begin()),
    std::make_move_iterator(steps.end()));
}

void transaction::transaction_context::add_insert_steps(std::vector<std::unique_ptr<execute_step>> steps, std::vector<std::function<void()>> &undo_actions) {
  insert_steps_.reserve(insert_steps_.size() + steps.size());
  orm_undo_actions_.reserve(orm_undo_actions_.size() + undo_actions.size());
  insert_steps_.insert(insert_steps_.end(), std::make_move_iterator(steps.begin()),
                       std::make_move_iterator(steps.end()));
  orm_undo_actions_.insert(orm_undo_actions_.end(), std::make_move_iterator(undo_actions.begin()),
                           std::make_move_iterator(undo_actions.end()));
  undo_actions.clear();
}

void transaction::transaction_context::add_update_steps(std::vector<std::unique_ptr<execute_step>> steps) {
  update_steps_.insert(
    update_steps_.end(),
    std::make_move_iterator(steps.begin()),
    std::make_move_iterator(steps.end()));
}

void transaction::transaction_context::add_remove_steps(std::vector<std::unique_ptr<execute_step>> steps) {
  remove_steps_.insert(
    remove_steps_.end(),
    std::make_move_iterator(steps.begin()),
    std::make_move_iterator(steps.end()));
}

bool transaction::transaction_context::add_snapshot(
  const void *identity, change_tracker::snapshot_restore restore) {
  std::lock_guard lock(snapshots_mutex_);
  if (std::any_of(snapshots_.begin(), snapshots_.end(), [identity](const auto &entry) {
        return entry.first == identity;
      })) {
    return false;
      }
  snapshots_.emplace_back(identity, std::move(restore));
  return true;
}

void transaction::transaction_context::remove_snapshot(const void *identity) {
  std::lock_guard lock(snapshots_mutex_);
  const auto snapshot = std::find_if(snapshots_.begin(), snapshots_.end(), [identity](const auto &entry) {
    return entry.first == identity;
  });
  if (snapshot != snapshots_.end()) {
    snapshots_.erase(snapshot);
  }
}

void transaction::transaction_context::restore_snapshots() {
  std::vector<std::pair<const void *, change_tracker::snapshot_restore>> snapshots;
  {
    std::lock_guard lock(snapshots_mutex_);
    snapshots.swap(snapshots_);
  }

  std::exception_ptr restore_error;
  for (auto it = snapshots.rbegin(); it != snapshots.rend(); ++it) {
    try {
      it->second();
    } catch (...) {
      if (!restore_error) {
        restore_error = std::current_exception();
      }
    }
  }
  if (restore_error) {
    std::rethrow_exception(restore_error);
  }
}

void transaction::transaction_context::clear_snapshots() noexcept {
  std::lock_guard lock(snapshots_mutex_);
  snapshots_.clear();
}


result<void, error> transaction::commit() const {
  if (!context_->active_) {
    return failure(make_error(error_code::InvalidOperation, "Transaction is not active."));
  }

  auto conn = session_.pool_.acquire();
  if (!conn.valid()) {
    return failure(make_error(error_code::FailedToAcquirePool,"Failed to acquire connection for transaction."));
  }

  return conn->begin()
    .and_then([this, &conn] { return execute_steps(conn, context_->insert_steps_); })
    .and_then([this, &conn] { return execute_steps(conn, context_->update_steps_); })
    .and_then([this, &conn] { return execute_steps(conn, context_->remove_steps_); })
    .and_then([&conn] { return conn->commit(); })
    .and_then([this] { return finalize_steps(context_->insert_steps_); })
    .and_then([this] { return finalize_steps(context_->update_steps_); })
    .and_then([this] { return finalize_steps(context_->remove_steps_); })
    .and_then([this] {
      context_->orm_undo_actions_.clear();
      context_->active_ = false;
      if (session_.transaction_context_ == context_) {
        session_.tracker_->complete_transaction();
      }
      context_->clear_snapshots();
      session_.finish_transaction(context_);

      return result<void, error>();
    });
}

result<void, error> transaction::rollback() const {
  if (!context_->active_) {
    return ok<void>();
  }

  for (auto it = context_->orm_undo_actions_.rbegin(); it != context_->orm_undo_actions_.rend(); ++it) {
    (*it)();
  }
  context_->orm_undo_actions_.clear();
  context_->insert_steps_.clear();
  context_->update_steps_.clear();
  context_->remove_steps_.clear();
  context_->restore_snapshots();

  context_->active_ = false;
  if (session_.transaction_context_ == context_) {
    session_.tracker_->complete_transaction();
  }
  session_.finish_transaction(context_);

  return ok<void>();
}

result<void, error> transaction::execute_steps(const connection_ptr &conn, std::vector<std::unique_ptr<execute_step>> &steps) const {
  for (auto &step : steps) {
    if (const auto result = step->prepare(*conn); !result.is_ok()) {
      return failure(result.err());
    }

    auto stmt = conn->prepare_cached(step->ctx());
    if (!stmt.is_ok()) {
      return failure(stmt.err());
    }

    if (const auto result = step->execute(*stmt); !result.is_ok()) {
      return failure(result.err());
    }
  }

  for (auto &step : steps) {
    if (const auto result = step->finalize(session_.object_cache_, session_.resolver_service_); !result.is_ok()) {
      return failure(result.err());
    }
  }

  return ok<void>();
}

result<void, error> transaction::finalize_steps(const std::vector<std::unique_ptr<execute_step>> &steps) const {
  for (auto &step : steps) {
    if (auto result = step->finalize(
          session_.object_cache_,
          session_.resolver_service_); !result) {
      return failure(result.err());
          }
  }

  return ok<void>();
}
}