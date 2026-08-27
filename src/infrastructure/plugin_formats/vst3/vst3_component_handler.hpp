#pragma once

#include "pluginterfaces/base/funknownimpl.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"

namespace daw::infrastructure::plugin_formats::vst3 {

// Minimal no-op IComponentHandler. VST3's IEditController::setComponentHandler
// requires a non-null handler in practice even when this phase never opens an
// editor and never records host-initiated automation (both explicitly out of
// scope — see ARCHITECTURE.md Fase 10, decisione 3): every method here is a
// safe no-op returning kResultOk, not a partial implementation of automation
// recording.
class Vst3ComponentHandler final
    : public Steinberg::U::Implements<Steinberg::U::Directly<Steinberg::Vst::IComponentHandler>> {
public:
    Steinberg::tresult PLUGIN_API beginEdit(Steinberg::Vst::ParamID id) override;
    Steinberg::tresult PLUGIN_API performEdit(Steinberg::Vst::ParamID id,
                                               Steinberg::Vst::ParamValue valueNormalized) override;
    Steinberg::tresult PLUGIN_API endEdit(Steinberg::Vst::ParamID id) override;
    Steinberg::tresult PLUGIN_API restartComponent(Steinberg::int32 flags) override;
};

}  // namespace daw::infrastructure::plugin_formats::vst3
