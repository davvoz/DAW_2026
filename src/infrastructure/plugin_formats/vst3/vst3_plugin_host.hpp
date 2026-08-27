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

// VST3 SDK adapter for daw::core::plugin_host::IPluginHost. Built on the
// SDK's own host-side helper classes (VST3::Hosting::Module for
// cross-platform .vst3 loading, Vst::PlugProvider for component/controller
// creation and connection) rather than a hand-rolled COM implementation —
// see ARCHITECTURE.md Fase 10, decisione 3: the same path Steinberg's own
// reference tools (validator, editorhost) are built on.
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
    // A Module's code must stay mapped for as long as any IPluginInstance
    // created from it is alive — cached here (by path) rather than letting
    // each instantiate() call load-and-discard the module, since one module
    // can expose several plug-in classes and scan()/instantiate() are
    // typically called for the same path more than once.
    std::shared_ptr<VST3::Hosting::Module> loadModule(const std::filesystem::path& path, std::string& error);

    std::unordered_map<std::string, std::shared_ptr<VST3::Hosting::Module>> moduleCache_;
    std::string lastError_;
};

}  // namespace daw::infrastructure::plugin_formats::vst3
