#ifndef MATADOR_ABSTRACT_TYPE_RESOLVER_HPP
#define MATADOR_ABSTRACT_TYPE_RESOLVER_HPP

#include "matador/query/relations/change_tracker.hpp"

#include <memory>
#include <typeindex>

namespace matador::query {
class abstract_resolver {
public:
  virtual ~abstract_resolver() = default;

  [[nodiscard]] const std::type_index& type() const { return type_; }
  void change_tracker(std::weak_ptr<class change_tracker> tracker) {
    change_tracker_ = std::move(tracker);
  }
  [[nodiscard]] std::shared_ptr<class change_tracker> change_tracker() const {
    return change_tracker_.lock();
  }

protected:
  explicit abstract_resolver(const std::type_index& ti) : type_(ti) {}

public:
  const std::type_index type_;


private:
  std::weak_ptr<class change_tracker> change_tracker_;
};
}
#endif //MATADOR_ABSTRACT_TYPE_RESOLVER_HPP