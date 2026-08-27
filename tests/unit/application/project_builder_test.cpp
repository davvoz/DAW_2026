#include "application/project_builder.hpp"

#include <memory>
#include <span>
#include <vector>

#include <gtest/gtest.h>

#include "application/graph_engine.hpp"
#include "application/mixer.hpp"
#include "core/project/project.hpp"
#include "dsp/timestretch/signalsmith_time_stretch.hpp"

namespace daw::application {
namespace {

using daw::core::clip::AudioClip;
using daw::core::clip::AudioSampleBuffer;
using daw::core::graph::TransportSnapshot;
using daw::core::project::Project;
using daw::core::project::Track;
using daw::core::routing::MixerBusId;
using daw::dsp::timestretch::SignalsmithTimeStretch;

constexpr std::uint32_t kMaxFramesPerBlock = 256;
constexpr std::uint32_t kNumFrames = 32;
constexpr double kSampleRate = 48000.0;

std::shared_ptr<AudioSampleBuffer> makeConstantBuffer(float value, double durationSeconds) {
    auto buffer = std::make_shared<AudioSampleBuffer>();
    buffer->sampleRate = kSampleRate;
    const auto numFrames = static_cast<std::size_t>(durationSeconds * kSampleRate);
    buffer->channels.assign(2, std::vector<float>(numFrames, value));
    return buffer;
}

AudioClip makeClip(float value, double startPositionSeconds, double durationSeconds) {
    AudioClip clip;
    clip.source = makeConstantBuffer(value, durationSeconds);
    clip.startPositionSeconds = startPositionSeconds;
    return clip;
}

Track makeTrack(std::string name, float value, double startPositionSeconds, double durationSeconds) {
    Track track;
    track.name = std::move(name);
    track.clips.push_back(makeClip(value, startPositionSeconds, durationSeconds));
    return track;
}

class ProjectBuilderTest : public ::testing::Test {
protected:
    ProjectBuilderTest() : engine_(kMaxFramesPerBlock), mixer_(engine_), outputL_(kNumFrames), outputR_(kNumFrames) {
        engine_.prepare(kSampleRate);
    }

    void process(double positionSeconds) {
        outputPointers_ = {outputL_.data(), outputR_.data()};
        engine_.processBlock(std::span<float* const>(outputPointers_.data(), outputPointers_.size()), kNumFrames,
                              TransportSnapshot{.positionSeconds = positionSeconds});
    }

    GraphEngine engine_;
    Mixer mixer_;
    SignalsmithTimeStretch stretch_;
    std::vector<float> outputL_;
    std::vector<float> outputR_;
    std::vector<float*> outputPointers_;
};

TEST_F(ProjectBuilderTest, EmptyProjectBuildsACleanSilentMaster) {
    const MixerBusId master = mixer_.addMasterBus("Master", 2);
    Project project;

    buildProject(project, master, engine_, mixer_, stretch_, nullptr);
    ASSERT_TRUE(engine_.build()) << engine_.lastErrorMessage();

    process(0.0);
    for (float s : outputL_) {
        EXPECT_FLOAT_EQ(s, 0.0f);
    }
}

TEST_F(ProjectBuilderTest, TwoTracksPlaySimultaneouslySummedOnMaster) {
    const MixerBusId master = mixer_.addMasterBus("Master", 2);
    Project project;
    project.tracks.push_back(makeTrack("Drums", 0.2f, 0.0, 2.0));
    project.tracks.push_back(makeTrack("Bass", 0.3f, 0.0, 2.0));

    buildProject(project, master, engine_, mixer_, stretch_, nullptr);
    ASSERT_TRUE(engine_.build()) << engine_.lastErrorMessage();

    process(1.0);  // both tracks active: summed on the shared master
    for (float s : outputL_) {
        EXPECT_NEAR(s, 0.5f, 1e-5f);
    }
}

TEST_F(ProjectBuilderTest, TrackOrderMatchesResultingMixerChannelOrder) {
    const MixerBusId master = mixer_.addMasterBus("Master", 2);
    Project project;
    project.tracks.push_back(makeTrack("Drums", 0.2f, 0.0, 1.0));
    project.tracks.push_back(makeTrack("Bass", 0.3f, 0.0, 1.0));
    project.tracks.push_back(makeTrack("Vocals", 0.4f, 0.0, 1.0));

    buildProject(project, master, engine_, mixer_, stretch_, nullptr);
    ASSERT_TRUE(engine_.build()) << engine_.lastErrorMessage();

    ASSERT_EQ(mixer_.channels().size(), 3u);
    EXPECT_EQ(mixer_.channels()[0].name, "Drums");
    EXPECT_EQ(mixer_.channels()[1].name, "Bass");
    EXPECT_EQ(mixer_.channels()[2].name, "Vocals");
}

TEST_F(ProjectBuilderTest, MutingOneTrackChannelSilencesOnlyThatTrack) {
    const MixerBusId master = mixer_.addMasterBus("Master", 2);
    Project project;
    project.tracks.push_back(makeTrack("Drums", 0.2f, 0.0, 2.0));
    project.tracks.push_back(makeTrack("Bass", 0.3f, 0.0, 2.0));

    buildProject(project, master, engine_, mixer_, stretch_, nullptr);
    ASSERT_TRUE(engine_.build()) << engine_.lastErrorMessage();

    for (const auto& command : mixer_.setChannelMute(daw::core::routing::MixerChannelId{0}, true)) {
        engine_.routeParameterCommand(command.nodeId, command.parameterId, command.value);
    }

    process(1.0);
    for (float s : outputL_) {
        EXPECT_NEAR(s, 0.3f, 1e-5f);  // only Bass audible
    }
}

}  // namespace
}  // namespace daw::application
