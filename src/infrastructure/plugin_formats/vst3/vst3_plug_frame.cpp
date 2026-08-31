#include "infrastructure/plugin_formats/vst3/vst3_plug_frame.hpp"

namespace daw::infrastructure::plugin_formats::vst3 {

Steinberg::tresult PLUGIN_API Vst3PlugFrame::resizeView(Steinberg::IPlugView* view, Steinberg::ViewRect* newSize) {
    if (view == nullptr || newSize == nullptr) {
        return Steinberg::kInvalidArgument;
    }
    view->onSize(newSize);
    return Steinberg::kResultTrue;
}

}
