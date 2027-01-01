#ifndef MATADOR_ABSTRACT_COLLECTION_PROXY_HPP
#define MATADOR_ABSTRACT_COLLECTION_PROXY_HPP

#include "matador/query/relations/collection_resolver.hpp"

#include "matador/query/model/identifier.hpp"

#include <iterator>
#include <vector>

namespace matador::query {
enum class collection_proxy_state {
  transient,  // not bound to session, standalone collection
  attached,   // bound to session with resolver
  detached    // was attached, session/resolver expired
};

// has many primitive
// relation<OwnerType, PrimitiveType>
// has many ptr
// relation<OwnerType, ObjectType>
// has many to many
// relation<OwnerType, ForeignType>

template<typename Type>
class collection_proxy_const_iterator;

template<typename Type>
class collection_proxy_iterator {
public:
  using value_type = Type;
  using reference = Type&;
  using pointer = Type*;
  using iterator_category = std::forward_iterator_tag;

  collection_proxy_iterator() = default;
  collection_proxy_iterator(typename std::vector<value_type>::iterator it)
  : it_(std::move(it)) {}

  reference operator*() {
    return *it_;
  }

  pointer operator->() {
    return &(*it_);
  }

  collection_proxy_iterator& operator++() {
    ++it_;
    return *this;
  }
  bool operator==(const collection_proxy_iterator& other) const {
    return it_ == other.it_;
  }
  bool operator!=(const collection_proxy_iterator& other) const {
    return !operator==(other);
  }

private:
  friend class collection_proxy_const_iterator<Type>;
  typename std::vector<value_type>::iterator it_;
};

template<typename Type>
class collection_proxy_const_iterator {
public:
  using value_type = Type;
  using reference = const Type&;
  using pointer = const Type*;
  using iterator_category = std::forward_iterator_tag;

  collection_proxy_const_iterator() = default;
  collection_proxy_const_iterator(typename std::vector<value_type>::const_iterator it)
  : it_(std::move(it)) {}

  // Allow construction from non-const iterator
  collection_proxy_const_iterator(const collection_proxy_iterator<Type>& other)
  : it_(other.it_) {}

  reference operator*() const {
    return *it_;
  }

  pointer operator->() const {
    return &(*it_);
  }

  collection_proxy_const_iterator& operator++() {
    ++it_;
    return *this;
  }

  bool operator==(const collection_proxy_const_iterator& other) const {
    return it_ == other.it_;
  }

  bool operator!=(const collection_proxy_const_iterator& other) const {
    return !operator==(other);
  }

private:
  typename std::vector<value_type>::const_iterator it_;
  // Allow const_iterator to access non-const iterator's data
  template<typename>
  friend class collection_proxy_const_iterator;
};

template<typename Type>
class abstract_collection_proxy {
public:
  using value_type = Type;
  using iterator = collection_proxy_iterator<value_type>;
  using const_iterator = collection_proxy_const_iterator<value_type>;

  virtual ~abstract_collection_proxy() = default;

  virtual void attach(std::weak_ptr<collection_resolver<Type>> resolver, identifier owner_id) = 0;

  virtual void push_back(const value_type& value) = 0;

  virtual iterator begin() = 0;
  virtual iterator end() = 0;

  virtual const_iterator begin() const = 0;
  virtual const_iterator end() const = 0;
  virtual const_iterator cbegin() const = 0;
  virtual const_iterator cend() const = 0;

  [[nodiscard]] virtual size_t size() = 0;
  [[nodiscard]] virtual size_t size() const = 0;
  [[nodiscard]] virtual bool empty() = 0;
  [[nodiscard]] virtual bool empty() const = 0;

  [[nodiscard]] virtual const identifier& owner_id() const = 0;
  [[nodiscard]] virtual std::shared_ptr<abstract_collection_proxy> snapshot() const = 0;
  virtual void restore(const abstract_collection_proxy &snapshot) = 0;

  void owner_info(const std::pair<std::type_index, identifier>& info) {
    owner_info_ = info;
  }

protected:
  abstract_collection_proxy() = default;
  explicit abstract_collection_proxy(const std::vector<value_type>& items)
  : items_(items) {}

protected:
  std::vector<value_type> items_;
  std::pair<std::type_index, identifier> owner_info_{typeid(void), {}};
};
}
#endif // MATADOR_ABSTRACT_COLLECTION_PROXY_HPP
