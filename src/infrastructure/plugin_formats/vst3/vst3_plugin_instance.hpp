#pragma once

#include <cstdint>
#include <memory>
#include <optional>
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
}

namespace daw::infrastructure::plugin_formats::vst3 {

class Vst3PluginInstance final : public daw::core::plugin_host::IPluginInstance {
public:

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

    void pushNoteOn(std::uint8_t pitch, float velocity01, std::int32_t sampleOffset) noexcept override;
    void pushNoteOff(std::uint8_t pitch, float velocity01, std::int32_t sampleOffset) noexcept override;

    [[nodiscard]] bool hasEditor() const noexcept override;
    [[nodiscard]] std::optional<daw::core::plugin_host::EditorSize> attachEditor(void* nativeParentWindow) override;
    [[nodiscard]] bool editorCanResize() const noexcept override;
    void resizeEditor(std::uint32_t width, std::uint32_t height) noexcept override;
    void detachEditor() noexcept override;

private:
    Vst3PluginInstance();

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
