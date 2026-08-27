#pragma once

namespace daw::gui::backend {
class MidiPlaybackController;
}

namespace daw::gui::mixer {

// Renders one strip per Mixer channel + one per bus (gain fader, pan where
// applicable, mute/solo) and applies edits directly through Mixer's own
// setters — no new domain logic, pure GUI over Fase 11's Mixer (see
// ARCHITECTURE.md Fase 14, seconda parte). Interactive only while
// `controller.isPlaying()`, since the Mixer it reads/writes is the one
// MidiPlaybackController::play() builds fresh each time; otherwise draws a
// placeholder message.
class MixerView {
public:
    // Call between ImGui::NewFrame() and ImGui::Render(), inside an active
    // ImGui window.
    void draw(daw::gui::backend::MidiPlaybackController& controller);
};

}  // namespace daw::gui::mixer
