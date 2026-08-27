#pragma once

namespace daw::gui::backend {
class PlaybackEngine;
}

namespace daw::gui::mixer {

// Renders one strip per Mixer channel + one per bus (gain fader, pan where
// applicable, mute/solo) and applies edits directly through Mixer's own
// setters — no new domain logic, pure GUI over Fase 11's Mixer (see
// ARCHITECTURE.md Fase 14, seconda parte). Interactive only while
// `engine.mixer()` is non-null, i.e. right after a
// successful PlaybackEngine::loadProject() call; otherwise draws a
// placeholder message.
class MixerView {
public:
    // Call between ImGui::NewFrame() and ImGui::Render(), inside an active
    // ImGui window.
    void draw(daw::gui::backend::PlaybackEngine& engine);
};

}  // namespace daw::gui::mixer
