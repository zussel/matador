#include "matador/query/internal/object_utils.hpp"

namespace matador::query {
bool object_key::operator==(const object_key &other) const {
  return type == other.type && id == other.id;
}

std::size_t object_key_hash::operator()(const object_key &k) const {
  size_t seed = std::hash<std::type_index>()(k.type);
  const size_t h2 = std::hash<identifier>()(k.id);
  seed ^= h2 + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2);
  return seed;
}
} // namespace matador::query