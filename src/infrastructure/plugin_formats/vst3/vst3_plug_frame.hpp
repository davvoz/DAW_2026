#pragma once

#include "pluginterfaces/base/funknownimpl.h"
#include "pluginterfaces/gui/iplugview.h"

namespace daw::infrastructure::plugin_formats::vst3 {

// Minimal IPlugFrame: the host-side counterpart an attached IPlugView expects to be able to reach
// via IPlugView::setFrame() before attached() is called. Steinberg's own reference host
// (public.sdk/samples/vst-hosting/editorhost) always sets this before attaching; some plug-ins
// (observed with a JUCE-based editor) rely on a non-null frame being present during attach for
// correct initial sizing, independent of whether the host ever needs to react to a live resize
// request. resizeView() here just accepts whatever size the plug-in proposes -- this host doesn't
// (yet) resize its own window in response to a plug-in-initiated resize.
class Vst3PlugFrame final : public Steinberg::U::Implements<Steinberg::U::Directly<Steinberg::IPlugFrame>> {
public:
    Steinberg::tresult PLUGIN_API resizeView(Steinberg::IPlugView* view, Steinberg::ViewRect* newSize) override;
};

}
