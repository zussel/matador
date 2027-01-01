#ifndef MATADOR_INSERT_VISIT_STATE_HPP
#define MATADOR_INSERT_VISIT_STATE_HPP

#include "matador/query/builder/query_builder_utils.hpp"

#include "matador/query/relations/change_tracker.hpp"

namespace matador::query {
/**
 * @brief Tracks entities and reversible mutations while an insert graph is built.
 *
 * An insert graph can visit the same entity through several relationships. This
 * state records visited identities and the object proxies involved so that
 * duplicate visits can be detected without generating duplicate insert steps.
 * It also collects modification trackers and undo actions until the complete
 * insert operation has been accepted.
 *
 * The state is used in two phases:
 * - During graph construction, call track() for every object proxy and append
 *   reversible changes to undo_actions.
 * - After a successful build, use associate() to associate the modification
 *   tracker. Commit the association with commit_association(), or undo a
 *   partial association with rollback_association().
 *
 * If graph construction fails, rollback_mutations() restores changes in reverse
 * registration order.
 */
struct insert_visit_state {
  using key_type = decltype(query_builder_context::visited_)::value_type;

  /**
   * @brief Identity information for an entity visited during graph traversal.
   */
  struct visited_entity {
    /// Stable identity key used to detect repeated visits.
    key_type key;
    /// Address of the underlying entity instance.
    const void *entity{};
    /// Address of the proxy associated with the entity.
    const void *proxy{};
  };

  /**
   * @brief Operations needed to validate, associate, and detach a tracker.
   *
   * The proxy is retained so association can be rolled back if a later proxy
   * rejects the tracker or another association operation throws.
   */
  struct tracker_binding {
    /// Object proxy to which the tracker may be associated.
    std::shared_ptr<void> proxy;
    /// Validates that the tracker can be associated with the proxy.
    std::function<result<void, error>(const std::shared_ptr<change_tracker> &)> validate;
    /// Attempts the association and reports whether it was newly established.
    std::function<result<bool, error>(const std::shared_ptr<change_tracker> &)> associate;
    /// Removes an association created by associate().
    std::function<void()> detach;
  };

  /// Entities encountered while traversing the insert graph.
  std::vector<visited_entity> entities;
  /// Tracker operations registered for distinct object proxies.
  std::vector<tracker_binding> tracker_bindings;
  /// Indices of tracker bindings associated during the current operation.
  std::vector<size_t> newly_associated;
  /// Mutations to execute in reverse order when graph construction is rolled back.
  std::vector<std::function<void()>> undo_actions;

  /**
   * @brief Reverts all recorded graph mutations.
   *
   * Undo actions are executed in reverse order and then discarded. The method
   * is noexcept; each registered action is expected not to throw.
   */
  void rollback_mutations() noexcept;

  /**
   * @brief Registers the proxy held by an object pointer for tracker association.
   *
   * A proxy is registered at most once. Null object pointers and proxies that
   * have already been registered are ignored.
   *
   * @tparam Type Entity type managed by the object pointer.
   * @param ptr Object pointer whose proxy should be tracked.
   */
  template<class Type>
  void track(const object_ptr<Type> &ptr);

  /**
   * @brief Validates and associates a modification tracker with all registered proxies.
   *
   * Validation is performed for every proxy before any association is made.
   * If association fails, associations created by this call are detached in
   * reverse order and the exception is rethrown.
   *
   * @param tracker Tracker to associate with the registered proxies.
   * @throws Any exception raised by proxy validation or association.
   */
  result<void, error> associate(const std::shared_ptr<change_tracker> &tracker);

  /**
   * @brief Rolls back associations created by the most recent associate() call.
   *
   * Associations are detached in reverse order. Existing associations that
   * were not created by the current call are left unchanged.
   */
  void rollback_association() noexcept;

  /**
   * @brief Accepts the current tracker associations.
   *
   * Clearing the rollback list makes the associations permanent for this
   * insert operation.
   */
  void commit_association() noexcept;
};

template <class Type> void insert_visit_state::track(const object_ptr<Type> &ptr) {
  auto proxy = object_ptr_access::proxy(ptr);
  if (!proxy ||
      std::find_if(tracker_bindings.begin(), tracker_bindings.end(), [&proxy](const auto &binding) {
        return binding.proxy.get() == proxy.get();
      }) != tracker_bindings.end()) {
    return;
  }

  tracker_bindings.push_back(
      {proxy, [ptr](const auto &tracker) { return object_ptr_access::validate_tracker_association(ptr, tracker); },
       [ptr](const auto &tracker) { return object_ptr_access::associate_tracker(ptr, tracker); },
       [ptr] { object_ptr_access::detach_tracker(ptr); }});
}
} // namespace matador::query
#endif // MATADOR_INSERT_VISIT_STATE_HPP
