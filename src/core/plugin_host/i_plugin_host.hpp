#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "core/plugin_host/i_plugin_instance.hpp"

namespace daw::core::plugin_host {

struct PluginDescriptor {
    std::string uniqueId;
    std::string name;
    std::string vendor;
    std::filesystem::path path;
};

// Format-agnostic plugin hosting port. Concrete adapters (VST3 — Phase 10;
// CLAP was considered as a second implementation per the original Phase 1
// decision but was dropped by explicit project decision, see
// ARCHITECTURE.md Fase 10) live in infrastructure/plugin_formats and
// implement this interface; Core and Application never reference a plugin
// format directly, which is what lets a new format be added without
// touching either.
class IPluginHost {
public:
    virtual ~IPluginHost() = default;

    // Not realtime-safe: scanning touches disk and probes/instantiates
    // plugins off the audio thread.
    [[nodiscard]] virtual std::vector<PluginDescriptor> scan(const std::filesystem::path& directory) = 0;

    // `sampleRate`/`maxBlockSizeFrames` are required up front (added Fase
    // 10): VST3's IAudioProcessor::setupProcessing() needs both before a
    // plugin can be activated, and nothing later in the lifecycle gives an
    // instance a second chance to receive them — GraphEngine::prepare()
    // only stores a sample rate for AudioBlockContext, it is not forwarded
    // to nodes as a construction/lifecycle hook. Returns nullptr (and sets
    // lastErrorMessage()) rather than throwing on failure — bus-arrangement
    // negotiation or controller creation can legitimately fail for a real
    // plugin, same non-throwing failure idiom as GraphEngine::build().
    [[nodiscard]] virtual std::unique_ptr<IPluginInstance> instantiate(const PluginDescriptor& descriptor,
                                                                        double sampleRate,
                                                                        std::uint32_t maxBlockSizeFrames) = 0;

    [[nodiscard]] virtual std::string lastErrorMessage() const = 0;
};

}  // namespace daw::core::plugin_host
