#include "gui/mixer/mixer_view.hpp"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include <imgui.h>

#include "application/insert_chain.hpp"
#include "application/mixer.hpp"
#include "core/plugin_host/i_plugin_host.hpp"
#include "gui/backend/playback_engine.hpp"
#include "gui/common/plugin_editor_window.hpp"
#include "gui/common/win32_file_dialog.hpp"
#include "infrastructure/filesystem/utf8_path.hpp"

namespace daw::gui::mixer {

using daw::application::Mixer;
using daw::application::PluginInsertHandle;
using daw::core::plugin_host::PluginDescriptor;
using daw::core::routing::MixerBus;
using daw::core::routing::MixerBusId;
using daw::core::routing::MixerChannel;
using daw::core::routing::MixerChannelId;

namespace {

constexpr float kGainMinDb = -60.0f;
constexpr float kGainMaxDb = 6.0f;
const ImVec2 kFaderSize(40.0f, 160.0f);

void drawChannelStrip(Mixer& mixer, daw::gui::backend::PlaybackEngine& engine, std::size_t index,
                       const MixerChannel& channel,
                       std::unordered_map<std::uint32_t, daw::gui::common::PluginEditorWindow>& openEditors) {
    const auto id = static_cast<MixerChannelId>(static_cast<std::uint32_t>(index));
    ImGui::PushID(static_cast<int>(index));
    ImGui::BeginGroup();
    ImGui::TextUnformatted(channel.name.c_str());

    float gainDb = channel.faderDb;
    if (ImGui::VSliderFloat("##gain", kFaderSize, &gainDb, kGainMinDb, kGainMaxDb, "%.1f dB")) {
        engine.postCommands(mixer.setChannelGainDb(id, gainDb));
    }

    if (channel.panNodeId.has_value()) {
        float pan = channel.pan;
        ImGui::SetNextItemWidth(kFaderSize.x);
        if (ImGui::SliderFloat("##pan", &pan, -1.0f, 1.0f, "%.2f")) {
            engine.postCommands(mixer.setChannelPan(id, pan));
        }
    }

    bool muted = channel.muted;
    if (ImGui::Checkbox("Mute", &muted)) {
        engine.postCommands(mixer.setChannelMute(id, muted));
    }
    bool soloed = channel.soloed;
    if (ImGui::Checkbox("Solo", &soloed)) {
        engine.postCommands(mixer.setChannelSolo(id, soloed));
    }

    ImGui::Separator();

    const auto inserts = engine.pluginInserts(id);
    for (std::size_t i = 0; i < inserts.size(); ++i) {
        const PluginInsertHandle& insert = inserts[i];
        ImGui::PushID(static_cast<int>(i));

        bool bypassed = insert.bypassed;
        if (ImGui::Checkbox("##bypass", &bypassed)) {
            engine.setPluginBypassed(id, insert.nodeId, bypassed);
        }
        ImGui::SameLine();
        ImGui::TextUnformatted(insert.instance != nullptr ? std::string(insert.instance->name()).c_str() : "?");
        ImGui::SameLine();

        if (insert.instance != nullptr && insert.instance->hasEditor()) {
            ImGui::SameLine();
            if (ImGui::SmallButton("UI")) {
                openEditors[static_cast<std::uint32_t>(insert.nodeId)].open(*insert.instance,
                                                                             std::string(insert.instance->name()));
            }
        }

        bool removed = false;
        if (ImGui::SmallButton("X")) {
            engine.removePluginInsert(id, insert.nodeId);
            removed = true;
        }

        if (!removed && insert.instance != nullptr) {
            const std::size_t numParameters = insert.instance->numParameters();
            for (std::size_t p = 0; p < numParameters; ++p) {
                const auto info = insert.instance->parameterInfo(p);
                float value = insert.parameterValues[p];
                ImGui::SetNextItemWidth(kFaderSize.x);
                if (ImGui::SliderFloat(info.name.c_str(), &value, info.minValue, info.maxValue)) {
                    engine.setPluginParameter(id, insert.nodeId, info.id, value);
                }
            }
        }

        ImGui::PopID();
        if (removed) {
            // removePluginInsert() erased this entry from the underlying vector, so `inserts` is
            // now stale -- stop iterating rather than reading past/through the invalidated span.
            break;
        }
    }

    if (ImGui::SmallButton("+ Plugin")) {
        ImGui::OpenPopup("AddPluginPopup");
    }
    if (ImGui::BeginPopup("AddPluginPopup")) {
        const auto available = engine.availablePlugins();
        if (available.empty()) {
            ImGui::TextUnformatted("Nessun plugin trovato.\nInstalla un VST3 o aggiungi una cartella.");
        }
        for (const PluginDescriptor& descriptor : available) {
            if (ImGui::Selectable(descriptor.name.c_str())) {
                [[maybe_unused]] const auto nodeId = engine.addPluginInsert(id, descriptor);
            }
        }
        ImGui::EndPopup();
    }

    ImGui::EndGroup();
    ImGui::PopID();
}

void drawBusStrip(Mixer& mixer, daw::gui::backend::PlaybackEngine& engine, std::size_t index, const MixerBus& bus) {
    const auto id = static_cast<MixerBusId>(static_cast<std::uint32_t>(index));
    ImGui::PushID(static_cast<int>(1000 + index));
    ImGui::BeginGroup();
    ImGui::TextUnformatted(bus.name.c_str());

    float gainDb = bus.faderDb;
    if (ImGui::VSliderFloat("##gain", kFaderSize, &gainDb, kGainMinDb, kGainMaxDb, "%.1f dB")) {
        engine.postCommands(mixer.setBusGainDb(id, gainDb));
    }

    bool muted = bus.muted;
    if (ImGui::Checkbox("Mute", &muted)) {
        engine.postCommands(mixer.setBusMute(id, muted));
    }

    ImGui::EndGroup();
    ImGui::PopID();
}

}

void MixerView::draw(daw::gui::backend::PlaybackEngine& engine) {
    Mixer* mixer = engine.mixer();
    if (mixer == nullptr) {
        ImGui::TextUnformatted("Premi Play per controllare il mixer.");
        return;
    }

    // The standard VST3 folder is scanned automatically at startup (PlaybackEngine's
    // constructor); this button is only for an extra, non-standard folder the user wants added.
    if (ImGui::Button("Aggiungi cartella plugin...")) {
        const std::string folder = daw::gui::common::openFolderDialog();
        if (!folder.empty()) {
            engine.scanPlugins(daw::infrastructure::filesystem::toNativePath(folder));
        }
    }
    ImGui::Separator();

    const auto channels = mixer->channels();

    // Close and drop any editor window whose insert no longer exists (removed via "X", or its
    // track removed) before drawing, so a stale window is never left dangling.
    std::unordered_set<std::uint32_t> liveInsertNodes;
    for (std::size_t i = 0; i < channels.size(); ++i) {
        const auto id = static_cast<MixerChannelId>(static_cast<std::uint32_t>(i));
        for (const auto& insert : engine.pluginInserts(id)) {
            liveInsertNodes.insert(static_cast<std::uint32_t>(insert.nodeId));
        }
    }
    for (auto it = openEditors_.begin(); it != openEditors_.end();) {
        if (liveInsertNodes.contains(it->first)) {
            ++it;
        } else {
            it = openEditors_.erase(it);
        }
    }

    for (std::size_t i = 0; i < channels.size(); ++i) {
        drawChannelStrip(*mixer, engine, i, channels[i], openEditors_);
        ImGui::SameLine();
    }
    const auto buses = mixer->buses();
    for (std::size_t i = 0; i < buses.size(); ++i) {
        drawBusStrip(*mixer, engine, i, buses[i]);
        ImGui::SameLine();
    }
}

}
