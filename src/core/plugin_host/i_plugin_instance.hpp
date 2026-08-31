#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "core/graph/i_audio_graph_node.hpp"

namespace daw::core::plugin_host {

using ParameterId = daw::core::graph::NodeParameterId;

struct ParameterInfo {
    ParameterId id{};
    std::string name;
    float minValue{0.0f};
    float maxValue{1.0f};
    float defaultValue{0.0f};
};

struct EditorSize {
    std::uint32_t width{0};
    std::uint32_t height{0};
};

class IPluginInstance : public daw::core::graph::IAudioGraphNode {
public:
    [[nodiscard]] virtual std::string_view name() const noexcept = 0;
    [[nodiscard]] virtual std::size_t numParameters() const noexcept = 0;
    [[nodiscard]] virtual ParameterInfo parameterInfo(std::size_t index) const = 0;

    [[nodiscard]] virtual float getParameterRealtime(ParameterId id) const noexcept = 0;

    // Queues a note event to be delivered on the *next* process() call, at the given sample
    // offset within that call's block. Only meaningful for an instrument-shaped instance (see
    // numInputChannels() == 0); an effect instance implements these as no-ops. velocity01 is
    // normalized 0..1. Called from the same thread that then calls process() -- no cross-thread
    // synchronization needed, unlike setParameterRealtime()/getParameterRealtime().
    virtual void pushNoteOn(std::uint8_t pitch, float velocity01, std::int32_t sampleOffset) noexcept = 0;
    virtual void pushNoteOff(std::uint8_t pitch, float velocity01, std::int32_t sampleOffset) noexcept = 0;

    // Native plugin editor GUI (VST3 IPlugView or equivalent). GUI-thread only -- never called
    // from the realtime audio thread. An instance with no native editor (or a format that doesn't
    // support one) reports hasEditor() == false and treats the rest as no-ops, same precedent as
    // pushNoteOn/pushNoteOff for capability-specific methods on this shared interface.
    [[nodiscard]] virtual bool hasEditor() const noexcept = 0;
    // Attaches the editor to nativeParentWindow (an HWND on Windows) and returns its preferred
    // content size, or nullopt if there's no editor or attaching failed.
    [[nodiscard]] virtual std::optional<EditorSize> attachEditor(void* nativeParentWindow) = 0;
    [[nodiscard]] virtual bool editorCanResize() const noexcept = 0;
    // Only meaningful when editorCanResize() is true; called when the host window's client area
    // changes size.
    virtual void resizeEditor(std::uint32_t width, std::uint32_t height) noexcept = 0;
    virtual void detachEditor() noexcept = 0;
};

}
