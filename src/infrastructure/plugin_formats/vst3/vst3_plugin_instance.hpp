#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "core/plugin_host/i_plugin_instance.hpp"

namespace VST3::Hosting {
class Module;
}

namespace Steinberg {
class FUnknown;
template <class I>
class IPtr;
namespace Vst {
class PlugProvider;
}
}  // namespace Steinberg

namespace daw::infrastructure::plugin_formats::vst3 {

// VST3 adapter for daw::core::plugin_host::IPluginInstance — a hosted VST3
// plug-in *is* the graph node GraphEngine::addNode() takes, no separate
// wrapper (see ARCHITECTURE.md Fase 10, decisione 4: IPluginInstance
// already extends IAudioGraphNode, confirming a design choice made in Fase
// 3). Pimpl'd (same reasoning as SignalsmithTimeStretch, Fase 5): keeps the
// VST3 SDK's own types (ProcessData, ParameterChanges, IComponent, ...) out
// of this public header.
class Vst3PluginInstance final : public daw::core::plugin_host::IPluginInstance {
public:
    // Negotiates a stereo-in/stereo-out bus arrangement, runs
    // setupProcessing/setActive/setProcessing, and returns nullptr (with
    // `error` set) if any step fails — same non-throwing failure idiom as
    // GraphEngine::build() (see ARCHITECTURE.md Fase 10, decisione 2).
    // `module` is kept alive for as long as the returned instance lives:
    // its code must stay mapped.
    static std::unique_ptr<Vst3PluginInstance> create(std::shared_ptr<VST3::Hosting::Module> module,
                                                        Steinberg::IPtr<Steinberg::Vst::PlugProvider> provider,
                                                        double sampleRate, std::uint32_t maxBlockSizeFrames,
                                                        std::string& error);

    ~Vst3PluginInstance() override;

    Vst3PluginInstance(const Vst3PluginInstance&) = delete;
    Vst3PluginInstance& operator=(const Vst3PluginInstance&) = delete;

    [[nodiscard]] std::string_view name() const noexcept override;
    [[nodiscard]] std::size_t numParameters() const noexcept override;
    [[nodiscard]] daw::core::plugin_host::ParameterInfo parameterInfo(std::size_t index) const override;
    [[nodiscard]] float getParameterRealtime(daw::core::plugin_host::ParameterId id) const noexcept override;

    void process(const daw::core::graph::AudioBlockContext& context) noexcept override;
    [[nodiscard]] std::uint32_t numInputChannels() const noexcept override;
    [[nodiscard]] std::uint32_t numOutputChannels() const noexcept override;
    void setParameterRealtime(daw::core::graph::NodeParameterId id, float value) noexcept override;

private:
    Vst3PluginInstance();

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace daw::infrastructure::plugin_formats::vst3
