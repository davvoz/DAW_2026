#include "gui/mixer/mixer_view.hpp"

#include <imgui.h>

#include "application/mixer.hpp"
#include "gui/backend/midi_playback_controller.hpp"

namespace daw::gui::mixer {

using daw::application::Mixer;
using daw::core::routing::MixerBus;
using daw::core::routing::MixerBusId;
using daw::core::routing::MixerChannel;
using daw::core::routing::MixerChannelId;

namespace {

constexpr float kGainMinDb = -60.0f;
constexpr float kGainMaxDb = 6.0f;
const ImVec2 kFaderSize(40.0f, 160.0f);

void drawChannelStrip(Mixer& mixer, daw::gui::backend::MidiPlaybackController& controller, std::size_t index,
                       const MixerChannel& channel) {
    const auto id = static_cast<MixerChannelId>(static_cast<std::uint32_t>(index));
    ImGui::PushID(static_cast<int>(index));
    ImGui::BeginGroup();
    ImGui::TextUnformatted(channel.name.c_str());

    float gainDb = channel.faderDb;
    if (ImGui::VSliderFloat("##gain", kFaderSize, &gainDb, kGainMinDb, kGainMaxDb, "%.1f dB")) {
        controller.postCommands(mixer.setChannelGainDb(id, gainDb));
    }

    if (channel.panNodeId.has_value()) {
        float pan = channel.pan;
        ImGui::SetNextItemWidth(kFaderSize.x);
        if (ImGui::SliderFloat("##pan", &pan, -1.0f, 1.0f, "%.2f")) {
            controller.postCommands(mixer.setChannelPan(id, pan));
        }
    }

    bool muted = channel.muted;
    if (ImGui::Checkbox("Mute", &muted)) {
        controller.postCommands(mixer.setChannelMute(id, muted));
    }
    bool soloed = channel.soloed;
    if (ImGui::Checkbox("Solo", &soloed)) {
        controller.postCommands(mixer.setChannelSolo(id, soloed));
    }

    ImGui::EndGroup();
    ImGui::PopID();
}

void drawBusStrip(Mixer& mixer, daw::gui::backend::MidiPlaybackController& controller, std::size_t index,
                   const MixerBus& bus) {
    const auto id = static_cast<MixerBusId>(static_cast<std::uint32_t>(index));
    ImGui::PushID(static_cast<int>(1000 + index));  // separate id space from channels
    ImGui::BeginGroup();
    ImGui::TextUnformatted(bus.name.c_str());

    float gainDb = bus.faderDb;
    if (ImGui::VSliderFloat("##gain", kFaderSize, &gainDb, kGainMinDb, kGainMaxDb, "%.1f dB")) {
        controller.postCommands(mixer.setBusGainDb(id, gainDb));
    }

    bool muted = bus.muted;
    if (ImGui::Checkbox("Mute", &muted)) {
        controller.postCommands(mixer.setBusMute(id, muted));
    }

    ImGui::EndGroup();
    ImGui::PopID();
}

}  // namespace

void MixerView::draw(daw::gui::backend::MidiPlaybackController& controller) {
    Mixer* mixer = controller.mixer();
    if (mixer == nullptr) {
        ImGui::TextUnformatted("Premi Play per controllare il mixer.");
        return;
    }

    const auto channels = mixer->channels();
    for (std::size_t i = 0; i < channels.size(); ++i) {
        drawChannelStrip(*mixer, controller, i, channels[i]);
        ImGui::SameLine();
    }
    const auto buses = mixer->buses();
    for (std::size_t i = 0; i < buses.size(); ++i) {
        drawBusStrip(*mixer, controller, i, buses[i]);
        ImGui::SameLine();
    }
}

}  // namespace daw::gui::mixer
