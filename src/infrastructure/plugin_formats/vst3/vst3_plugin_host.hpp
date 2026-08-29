#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/plugin_host/i_plugin_host.hpp"

namespace VST3::Hosting {
class Module;
}

namespace daw::infrastructure::plugin_formats::vst3 {

class Vst3PluginHost final : public daw::core::plugin_host::IPluginHost {
public:
    Vst3PluginHost();
    ~Vst3PluginHost() override;

    Vst3PluginHost(const Vst3PluginHost&) = delete;
    Vst3PluginHost& operator=(const Vst3PluginHost&) = delete;

    [[nodiscard]] std::vector<daw::core::plugin_host::PluginDescriptor> scan(
        const std::filesystem::path& directory) override;

    [[nodiscard]] std::unique_ptr<daw::core::plugin_host::IPluginInstance> instantiate(
        const daw::core::plugin_host::PluginDescriptor& descriptor, double sampleRate,
        std::uint32_t maxBlockSizeFrames) override;

    [[nodiscard]] std::string lastErrorMessage() const override;

private:

    std::shared_ptr<VST3::Hosting::Module> loadModule(const std::filesystem::path& path, std::string& error);

    std::unordered_map<std::string, std::shared_ptr<VST3::Hosting::Module>> moduleCache_;
    std::string lastError_;
};

}
