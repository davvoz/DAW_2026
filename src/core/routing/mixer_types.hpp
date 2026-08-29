#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "core/graph/node_id.hpp"

namespace daw::core::routing {

enum class MixerChannelId : std::uint32_t {};
enum class MixerBusId : std::uint32_t {};
enum class MixerSendId : std::uint32_t {};

struct MixerChannel {
    std::string name;
    daw::core::graph::NodeId gainNodeId{};
    std::optional<daw::core::graph::NodeId> panNodeId;
    std::uint32_t numChannels{1};

    float faderDb{0.0f};
    float pan{0.0f};
    bool muted{false};
    bool soloed{false};
};

struct MixerBus {
    std::string name;
    daw::core::graph::NodeId gainNodeId{};
    std::uint32_t numChannels{2};

    float faderDb{0.0f};
    bool muted{false};
};

struct MixerSend {
    daw::core::graph::NodeId gainNodeId{};
    MixerChannelId source{};
    MixerBusId destination{};
    float levelDb{0.0f};
};

}
