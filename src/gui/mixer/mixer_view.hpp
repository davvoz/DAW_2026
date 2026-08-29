#pragma once

namespace daw::gui::backend {
class PlaybackEngine;
}

namespace daw::gui::mixer {

class MixerView {
public:

    void draw(daw::gui::backend::PlaybackEngine& engine);
};

}
