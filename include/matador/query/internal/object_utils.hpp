#ifndef MATADOR_OBJECT_UTILS_HPP
#define MATADOR_OBJECT_UTILS_HPP

#include "matador/query/model/identifier.hpp"

#include <typeindex>

namespace matador::query {
// Eindeutiger Schlüssel für die Identity Map (Typ + ID)
struct object_key {
  std::type_index type;
  identifier id; // Einfachheitshalber als String, alternativ std::any mit Custom Comparator

  bool operator==(const object_key& other) const;
};

// Hash-Funktion für EntityKey, damit er in unordered_map genutzt werden kann
struct object_key_hash {
  std::size_t operator()(const object_key& k) const;
};
}

#endif // MATADOR_OBJECT_UTILS_HPP
