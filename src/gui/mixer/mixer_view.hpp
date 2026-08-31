#pragma once

#include <cstdint>
#include <unordered_map>

#include "gui/common/plugin_editor_window.hpp"

namespace daw::gui::backend {
class PlaybackEngine;
}

namespace daw::gui::mixer {

class MixerView {
public:

    void draw(daw::gui::backend::PlaybackEngine& engine);

private:
    // Keyed by the underlying NodeId of each plugin insert. Reconciled every draw() against the
    // currently live inserts -- an entry whose insert no longer exists (removed, or its track
    // removed) is closed and dropped, so a plugin editor window never outlives the insert it
    // belongs to.
    std::unordered_map<std::uint32_t, daw::gui::common::PluginEditorWindow> openEditors_;
};

}
