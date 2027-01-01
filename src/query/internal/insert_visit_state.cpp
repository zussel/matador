#include "matador/query/internal/insert_visit_state.hpp"

namespace matador::query {

void insert_visit_state::rollback_mutations() noexcept {
  for (auto it = undo_actions.rbegin(); it != undo_actions.rend(); ++it) {
    (*it)();
  }
  undo_actions.clear();
}

result<void, error> insert_visit_state::associate(const std::shared_ptr<change_tracker> &tracker) {
  for (const auto &binding : tracker_bindings) {
    if (const auto res = binding.validate(tracker); !res) {
      return res;
    }
  }

  try {
    newly_associated.reserve(tracker_bindings.size());
    for (size_t i = 0; i < tracker_bindings.size(); ++i) {
      if (const auto res = tracker_bindings[i].associate(tracker); res) {
        if (res.value()) {
          newly_associated.push_back(i);
        } else {
        rollback_association();
        }
      } else {
        rollback_association();

        return failure(res.err());
      }
    }
  } catch (const std::exception &ex) {
    rollback_association();

    return failure(error(error_code::Failure, ex.what()));
  }

  return ok<void>();
}

void insert_visit_state::rollback_association() noexcept {
  for (auto it = newly_associated.rbegin(); it != newly_associated.rend(); ++it) {
    tracker_bindings[*it].detach();
  }
  newly_associated.clear();
}

void insert_visit_state::commit_association() noexcept {
  newly_associated.clear();
}
} // namespace matador::query