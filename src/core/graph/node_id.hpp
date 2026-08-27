#pragma once

#include <cstdint>

namespace daw::core::graph {

// Stable identity for a node owned by GraphEngine (application layer).
// Deliberately opaque (not just a raw uint32_t) so a NodeId can't be
// silently mixed up with any other integer, e.g. a frame count.
enum class NodeId : std::uint32_t {};

}  // namespace daw::core::graph
