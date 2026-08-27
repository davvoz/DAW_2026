#include "dsp/timestretch/signalsmith_time_stretch.hpp"

#include <algorithm>
#include <vector>

// signalsmith-stretch.h is header-only: its template instantiations compile
// as part of *this* translation unit, so our own /W4 /WX would otherwise
// turn every warning in a third-party header we don't control into a build
// failure here — unlike RtAudio (Fase 1), which is a separately compiled
// static library and never shares a TU (and therefore warning flags) with
// our code. Bracketing just the include keeps /WX strict for our own code
// below.
#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include <signalsmith-stretch/signalsmith-stretch.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

namespace daw::dsp::timestretch {

struct SignalsmithTimeStretch::Impl {
    signalsmith::stretch::SignalsmithStretch<float> stretch;
};

SignalsmithTimeStretch::SignalsmithTimeStretch() : impl_(std::make_unique<Impl>()) {}
SignalsmithTimeStretch::~SignalsmithTimeStretch() = default;
SignalsmithTimeStretch::SignalsmithTimeStretch(SignalsmithTimeStretch&&) noexcept = default;
SignalsmithTimeStretch& SignalsmithTimeStretch::operator=(SignalsmithTimeStretch&&) noexcept = default;

namespace {

// Signalsmith Stretch has no equivalent of Ableton's named warp modes — it
// exposes lower-level block/interval configuration instead. This is a
// declared heuristic mapping (see ARCHITECTURE.md Fase 5), not a
// reproduction of any proprietary algorithm: shorter analysis windows
// preserve transients better (favoring percussive material), longer
// windows smooth better (favoring sustained/tonal material). `Complex`
// keeps the library's own considered-good default; `ComplexPro` uses the
// same window but additionally enables formant compensation, which is a
// real, distinct capability of the library (preserves timbral character
// under pitch-shift instead of the "chipmunk" effect), not just a relabel.
struct BlockConfig {
    double blockSeconds;
    double intervalSeconds;
};

BlockConfig blockConfigFor(TimeStretchMode mode) {
    switch (mode) {
        case TimeStretchMode::Beats:
            return {0.06, 0.015};
        case TimeStretchMode::Tones:
            return {0.18, 0.045};
        case TimeStretchMode::Texture:
            return {0.24, 0.060};
        case TimeStretchMode::Complex:
        case TimeStretchMode::ComplexPro:
            return {0.12, 0.030};
    }
    return {0.12, 0.030};
}

}  // namespace

void SignalsmithTimeStretch::prepare(double sampleRate, std::uint32_t numChannels, TimeStretchMode mode) {
    const BlockConfig config = blockConfigFor(mode);
    impl_->stretch.configure(static_cast<int>(numChannels), static_cast<int>(sampleRate * config.blockSeconds),
                              static_cast<int>(sampleRate * config.intervalSeconds));
    impl_->stretch.setFormantFactor(1.0f, /*compensatePitch=*/mode == TimeStretchMode::ComplexPro);
}

void SignalsmithTimeStretch::setParameters(const TimeStretchParameters& parameters) {
    // stretchRatio is deliberately not applied here — see the doc comment
    // on ITimeStretchAlgorithm::process(): the ratio used by process() is
    // whatever inputFrames/outputFrames implies for that call.
    impl_->stretch.setTransposeSemitones(static_cast<float>(parameters.pitchShiftSemitones));
}

std::size_t SignalsmithTimeStretch::inputLatency() const noexcept {
    return static_cast<std::size_t>(std::max(0, impl_->stretch.inputLatency()));
}

std::size_t SignalsmithTimeStretch::outputLatency() const noexcept {
    return static_cast<std::size_t>(std::max(0, impl_->stretch.outputLatency()));
}

std::size_t SignalsmithTimeStretch::intervalFrames() const noexcept {
    return static_cast<std::size_t>(std::max(0, impl_->stretch.intervalSamples()));
}

std::size_t SignalsmithTimeStretch::seekFrames(double playbackRatio) const noexcept {
    return static_cast<std::size_t>(
        std::max(0, impl_->stretch.outputSeekLength(static_cast<float>(playbackRatio))));
}

void SignalsmithTimeStretch::seek(std::span<const float* const> inputChannels, std::size_t seekFrames) {
    // Fase 9 Design Review, third pass: this whole seek()/process()/
    // finish() lifecycle replaced two earlier, failed attempts at folding
    // seek logic into process() itself (see i_time_stretch_algorithm.hpp
    // and ARCHITECTURE.md Fase 9 for the full history — both produced a
    // fixed ~latency systematic offset because the *caller*, not the
    // algorithm, is the only one who knows the time-map needed to compute
    // correct lookahead). This mirrors the reference usage documented in
    // the vendored library's own cmd/main.cpp.
    impl_->stretch.outputSeek(inputChannels.data(), static_cast<int>(seekFrames));
}

std::size_t SignalsmithTimeStretch::process(std::span<const float* const> inputChannels, std::size_t inputFrames,
                                             std::span<float* const> outputChannels, std::size_t outputFrames) {
    if (outputFrames == 0) {
        return 0;
    }
    // inputFrames == 0 is valid here (unlike the old exact()-based
    // design): a caller mid-stream may have no new real input for a given
    // output span (e.g. right at the tail of the source) and the
    // library's raw process() handles that directly, unlike exact()'s
    // one-shot ratio computation which would divide by zero.
    impl_->stretch.process(inputChannels.data(), static_cast<int>(inputFrames), outputChannels.data(),
                            static_cast<int>(outputFrames));
    return outputFrames;
}

std::size_t SignalsmithTimeStretch::finish(std::span<float* const> outputChannels, std::size_t outputFrames) {
    if (outputFrames == 0) {
        return 0;
    }
    impl_->stretch.flush(outputChannels.data(), static_cast<int>(outputFrames));
    return outputFrames;
}

void SignalsmithTimeStretch::reset() { impl_->stretch.reset(); }

}  // namespace daw::dsp::timestretch
