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

class IPluginHost {
public:
    virtual ~IPluginHost() = default;

    [[nodiscard]] virtual std::vector<PluginDescriptor> scan(const std::filesystem::path& directory) = 0;

    [[nodiscard]] virtual std::unique_ptr<IPluginInstance> instantiate(const PluginDescriptor& descriptor,
                                                                        double sampleRate,
                                                                        std::uint32_t maxBlockSizeFrames) = 0;

    [[nodiscard]] virtual std::string lastErrorMessage() const = 0;
};

}
