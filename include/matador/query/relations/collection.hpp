#ifndef COLLECTION_HPP
#define COLLECTION_HPP

#include "matador/query/relations/collection_proxy.hpp"

namespace matador::query {

template < class Type >
class collection {
public:
  using value_type = typename abstract_collection_proxy<Type>::value_type;
  using iterator = typename abstract_collection_proxy<Type>::iterator;
  using const_iterator = typename abstract_collection_proxy<Type>::const_iterator;

  collection()
  : proxy_(std::make_shared<collection_proxy<Type>>()) {}
  explicit collection(std::shared_ptr<collection_proxy<Type>> proxy)
  : proxy_(std::move(proxy)) {}
  explicit collection(std::vector<Type> items)
  : proxy_(std::make_shared<collection_proxy<Type>>(std::move(items))) {}
  collection(const collection& other) = default;

  void push_back(const value_type& value) {
    proxy_->push_back(value);
  }

  iterator begin() {
    return proxy_->begin();
  }

  iterator end() {
    return proxy_->end();
  }

  const_iterator begin() const {
    return proxy_->cbegin();
  }

  const_iterator end() const {
    return proxy_->cend();
  }

  [[nodiscard]] size_t size() const {
    return proxy_->size();
  }

  [[nodiscard]] bool empty() const {
    return proxy_->empty();
  }

  void reset(std::shared_ptr<abstract_collection_proxy<Type>> proxy) {
    proxy_ = std::move(proxy);
  }

  [[nodiscard]] std::shared_ptr<abstract_collection_proxy<Type>> proxy() {
    return proxy_;
  }

  [[nodiscard]] std::shared_ptr<const abstract_collection_proxy<Type>> proxy() const {
    return proxy_;
  }

  void restore_proxy(const std::shared_ptr<abstract_collection_proxy<Type>> &snapshot) {
    if (!proxy_ || !snapshot) {
      throw std::invalid_argument("Cannot restore an empty collection proxy snapshot");
    }
    proxy_->restore(*snapshot);
  }


  void owner_info(const std::pair<std::type_index, identifier>& info) {
    proxy_->owner_info(info);
  }

private:
  std::shared_ptr<abstract_collection_proxy<Type>> proxy_;
};

}

namespace matador {
template <typename Type>
using collection = query::collection<Type>;
}
#endif //COLLECTION_HPP
