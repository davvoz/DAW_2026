#include "infrastructure/plugin_formats/vst3/vst3_plugin_instance.hpp"

#include <algorithm>
#include <vector>

#include "infrastructure/plugin_formats/vst3/vst3_component_handler.hpp"

#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/vst/hosting/plugprovider.h"
#include "public.sdk/source/vst/hosting/processdata.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

namespace daw::infrastructure::plugin_formats::vst3 {

namespace {

using Steinberg::FUnknownPtr;
using Steinberg::int32;
using Steinberg::IPtr;
using Steinberg::kResultOk;
using Steinberg::kResultTrue;
using Steinberg::Vst::HostProcessData;
using Steinberg::Vst::IAudioProcessor;
using Steinberg::Vst::IComponent;
using Steinberg::Vst::IEditController;
using Steinberg::Vst::kAudio;
using Steinberg::Vst::kInput;
using Steinberg::Vst::kOutput;
using Steinberg::Vst::kRealtime;
using Steinberg::Vst::kSample32;
using Steinberg::Vst::ParameterChanges;
using Steinberg::Vst::PlugProvider;
using Steinberg::Vst::ProcessSetup;
using Steinberg::Vst::SpeakerArrangement;

// String128 is UTF-16 (char16); every parameter/class name this adapter
// deals with (Steinberg's own sample plug-ins, and the great majority of
// real ones) is plain ASCII, so a narrowing copy is sufficient here — this
// is a display label for logs/UI, not something round-tripped back through
// the VST3 API.
std::string narrow(const Steinberg::Vst::TChar* wide) {
    std::string result;
    for (int i = 0; i < 128 && wide[i] != 0; ++i) {
        const auto codeUnit = static_cast<char32_t>(wide[i]);
        result.push_back(codeUnit < 128 ? static_cast<char>(codeUnit) : '?');
    }
    return result;
}

}  // namespace

struct Vst3PluginInstance::Impl {
    struct PendingChange {
        Steinberg::Vst::ParamID id{0};
        float value{0.0f};
        bool dirty{false};
    };

    std::shared_ptr<VST3::Hosting::Module> module;
    IPtr<PlugProvider> provider;
    IPtr<IComponent> component;
    IPtr<IAudioProcessor> audioProcessor;
    IPtr<IEditController> controller;
    std::unique_ptr<Vst3ComponentHandler> componentHandler;

    std::string name;
    std::uint32_t numChannels{0};
    bool active{false};

    std::unique_ptr<HostProcessData> processData;
    std::unique_ptr<ParameterChanges> inputParameterChanges;
    std::unique_ptr<ParameterChanges> outputParameterChanges;  // discarding sink, no consumer yet

    std::vector<daw::core::plugin_host::ParameterInfo> parameterInfos;
    std::vector<PendingChange> pending;  // realtime pending-value buffer, see setParameterRealtime()

    ~Impl() {
        if (audioProcessor && active) {
            audioProcessor->setProcessing(false);
        }
        if (component && active) {
            component->setActive(false);
        }
        if (controller) {
            controller->setComponentHandler(nullptr);
        }
    }
};

Vst3PluginInstance::Vst3PluginInstance() : impl_(std::make_unique<Impl>()) {}

Vst3PluginInstance::~Vst3PluginInstance() = default;

std::unique_ptr<Vst3PluginInstance> Vst3PluginInstance::create(std::shared_ptr<VST3::Hosting::Module> module,
                                                                 IPtr<PlugProvider> provider, double sampleRate,
                                                                 std::uint32_t maxBlockSizeFrames,
                                                                 std::string& error) {
    auto self = std::unique_ptr<Vst3PluginInstance>(new Vst3PluginInstance());
    Impl& impl = *self->impl_;
    impl.module = std::move(module);
    impl.provider = provider;
    impl.component = provider->getComponentPtr();
    impl.controller = provider->getControllerPtr();

    if (!impl.component) {
        error = "plug-in provided no component";
        return nullptr;
    }

    impl.audioProcessor = FUnknownPtr<IAudioProcessor>(impl.component);
    if (!impl.audioProcessor) {
        error = "component does not implement IAudioProcessor";
        return nullptr;
    }

    // Exactly one stereo input bus and one stereo output bus — sidechain/
    // multi-bus is explicitly out of scope this phase (ARCHITECTURE.md
    // Fase 10, decisione 6): reject cleanly rather than half-support it.
    if (impl.component->getBusCount(kAudio, kInput) != 1 || impl.component->getBusCount(kAudio, kOutput) != 1) {
        error = "plug-in does not expose exactly one audio input bus and one audio output bus";
        return nullptr;
    }
    SpeakerArrangement stereoIn = Steinberg::Vst::SpeakerArr::kStereo;
    SpeakerArrangement stereoOut = Steinberg::Vst::SpeakerArr::kStereo;
    if (impl.audioProcessor->setBusArrangements(&stereoIn, 1, &stereoOut, 1) != kResultTrue) {
        error = "plug-in rejected a stereo/stereo bus arrangement";
        return nullptr;
    }
    impl.component->activateBus(kAudio, kInput, 0, true);
    impl.component->activateBus(kAudio, kOutput, 0, true);
    impl.numChannels = 2;

    ProcessSetup setup{};
    setup.processMode = kRealtime;
    setup.symbolicSampleSize = kSample32;
    setup.maxSamplesPerBlock = static_cast<int32>(maxBlockSizeFrames);
    setup.sampleRate = sampleRate;
    if (impl.audioProcessor->setupProcessing(setup) != kResultTrue) {
        error = "setupProcessing failed";
        return nullptr;
    }

    if (impl.component->setActive(true) != kResultTrue) {
        error = "setActive(true) failed";
        return nullptr;
    }
    impl.active = true;
    if (impl.audioProcessor->setProcessing(true) != kResultTrue) {
        error = "setProcessing(true) failed";
        return nullptr;
    }

    impl.name = provider->getClassInfo().name();

    impl.processData = std::make_unique<HostProcessData>();
    // bufferSamples=0: only the AudioBusBuffers *structure* is set up here;
    // channel pointers are assigned per block directly from
    // AudioBlockContext (see process()) — no buffer ownership/allocation
    // by this class, same "reserve structure once, point at caller's
    // buffers every block" discipline as every other node in this codebase.
    impl.processData->prepare(*impl.component, 0, kSample32);

    if (impl.controller) {
        impl.componentHandler = std::make_unique<Vst3ComponentHandler>();
        impl.controller->setComponentHandler(impl.componentHandler.get());

        const int32 count = impl.controller->getParameterCount();
        for (int32 i = 0; i < count; ++i) {
            Steinberg::Vst::ParameterInfo info{};
            if (impl.controller->getParameterInfo(i, info) != kResultTrue) continue;

            daw::core::plugin_host::ParameterInfo coreInfo;
            coreInfo.id = static_cast<daw::core::graph::NodeParameterId>(info.id);
            coreInfo.name = narrow(info.title);
            coreInfo.minValue = 0.0f;  // VST3 parameters are always normalized [0,1]
            coreInfo.maxValue = 1.0f;
            coreInfo.defaultValue = static_cast<float>(info.defaultNormalizedValue);
            impl.parameterInfos.push_back(coreInfo);
            impl.pending.push_back({info.id, static_cast<float>(info.defaultNormalizedValue), false});
        }
    }

    // Both pre-sized to numParameters so addParameterData()'s reuse path
    // never allocates on the audio thread (see ARCHITECTURE.md Fase 10,
    // decisione 5) — outputParameterChanges has no reader yet (no
    // automation write-back until Fase 13), but a plugin is still free to
    // call addParameterData on it during process(), and that must stay
    // allocation-free too, not just the input side.
    impl.inputParameterChanges = std::make_unique<ParameterChanges>(static_cast<int32>(impl.parameterInfos.size()));
    impl.outputParameterChanges = std::make_unique<ParameterChanges>(static_cast<int32>(impl.parameterInfos.size()));

    return self;
}

std::string_view Vst3PluginInstance::name() const noexcept { return impl_->name; }

std::size_t Vst3PluginInstance::numParameters() const noexcept { return impl_->parameterInfos.size(); }

daw::core::plugin_host::ParameterInfo Vst3PluginInstance::parameterInfo(std::size_t index) const {
    return impl_->parameterInfos.at(index);
}

float Vst3PluginInstance::getParameterRealtime(daw::core::plugin_host::ParameterId id) const noexcept {
    const auto vstId = static_cast<Steinberg::Vst::ParamID>(id);
    for (const auto& change : impl_->pending) {
        if (change.id == vstId) return change.value;
    }
    return 0.0f;
}

void Vst3PluginInstance::setParameterRealtime(daw::core::graph::NodeParameterId id, float value) noexcept {
    const auto vstId = static_cast<Steinberg::Vst::ParamID>(id);
    for (auto& change : impl_->pending) {
        if (change.id == vstId) {
            change.value = value;
            change.dirty = true;
            return;
        }
    }
    // Unrecognized parameter id: ignored by convention, not an error — same
    // contract every IAudioGraphNode::setParameterRealtime() already
    // documents (see i_audio_graph_node.hpp).
}

std::uint32_t Vst3PluginInstance::numInputChannels() const noexcept { return impl_->numChannels; }
std::uint32_t Vst3PluginInstance::numOutputChannels() const noexcept { return impl_->numChannels; }

void Vst3PluginInstance::process(const daw::core::graph::AudioBlockContext& context) noexcept {
    Impl& impl = *impl_;

    // Flush this block's pending parameter changes into the VST3 queue.
    // Both setParameterRealtime() and process() are audio-thread-only and
    // always called from the same thread in this codebase (GraphEngine
    // drains the command queue and walks nodes from one callback), so this
    // is same-thread sequential state, not a cross-thread handoff — see
    // ARCHITECTURE.md Fase 10, decisione 5. The audio thread never calls
    // IEditController here, only this queue: the sanctioned VST3
    // realtime-automation path.
    impl.inputParameterChanges->clearQueue();
    impl.outputParameterChanges->clearQueue();
    for (auto& change : impl.pending) {
        if (!change.dirty) continue;
        int32 queueIndex = 0;
        if (auto* queue = impl.inputParameterChanges->addParameterData(change.id, queueIndex)) {
            int32 pointIndex = 0;
            queue->addPoint(0, change.value, pointIndex);
        }
        change.dirty = false;
    }

    for (std::uint32_t c = 0; c < impl.numChannels; ++c) {
        impl.processData->setChannelBuffer(Steinberg::Vst::kInput, 0, static_cast<int32>(c),
                                            const_cast<float*>(context.inputs.size() > c ? context.inputs[c]
                                                                                          : nullptr));
        impl.processData->setChannelBuffer(Steinberg::Vst::kOutput, 0, static_cast<int32>(c),
                                            context.outputs.size() > c ? context.outputs[c] : nullptr);
    }

    Steinberg::Vst::ProcessContext processContext{};
    processContext.state = Steinberg::Vst::ProcessContext::kContTimeValid;
    processContext.sampleRate = context.sampleRate;
    processContext.projectTimeSamples = context.transport.positionSamples;
    processContext.continousTimeSamples = context.transport.positionSamples;
    if (context.transport.musicalPositionValid) {
        processContext.state |= Steinberg::Vst::ProcessContext::kProjectTimeMusicValid;
        processContext.projectTimeMusic = context.transport.positionQuarterNotes;
    }
    if (context.transport.tempoValid) {
        processContext.state |= Steinberg::Vst::ProcessContext::kTempoValid;
        processContext.tempo = context.transport.tempoBpm;
    }
    if (context.transport.timeSigValid) {
        processContext.state |= Steinberg::Vst::ProcessContext::kTimeSigValid;
        processContext.timeSigNumerator = static_cast<int32>(context.transport.timeSigNumerator);
        processContext.timeSigDenominator = static_cast<int32>(context.transport.timeSigDenominator);
    }
    if (context.transport.isPlaying) processContext.state |= Steinberg::Vst::ProcessContext::kPlaying;
    if (context.transport.isLooping) processContext.state |= Steinberg::Vst::ProcessContext::kCycleActive;
    if (context.transport.isRecording) processContext.state |= Steinberg::Vst::ProcessContext::kRecording;

    auto& data = *impl.processData;
    data.numSamples = static_cast<int32>(context.numFrames);
    data.inputParameterChanges = impl.inputParameterChanges.get();
    data.outputParameterChanges = impl.outputParameterChanges.get();
    data.processContext = &processContext;

    impl.audioProcessor->process(data);
}

}  // namespace daw::infrastructure::plugin_formats::vst3
