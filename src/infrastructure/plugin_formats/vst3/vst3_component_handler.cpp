#include "infrastructure/plugin_formats/vst3/vst3_component_handler.hpp"

namespace daw::infrastructure::plugin_formats::vst3 {

Steinberg::tresult PLUGIN_API Vst3ComponentHandler::beginEdit(Steinberg::Vst::ParamID) {
    return Steinberg::kResultOk;
}

Steinberg::tresult PLUGIN_API Vst3ComponentHandler::performEdit(Steinberg::Vst::ParamID,
                                                                  Steinberg::Vst::ParamValue) {
    return Steinberg::kResultOk;
}

Steinberg::tresult PLUGIN_API Vst3ComponentHandler::endEdit(Steinberg::Vst::ParamID) {
    return Steinberg::kResultOk;
}

Steinberg::tresult PLUGIN_API Vst3ComponentHandler::restartComponent(Steinberg::int32) {
    return Steinberg::kResultOk;
}

}  // namespace daw::infrastructure::plugin_formats::vst3
