#include "gui/project/project_file.hpp"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

#include <gtest/gtest.h>

#include "core/looping/loop_region.hpp"
#include "core/midi/midi_event.hpp"
#include "core/tempo/tempo_point.hpp"
#include "core/tempo/time_signature.hpp"
#include "core/warping/warp_marker.hpp"
#include "core/warping/warp_mode.hpp"

namespace daw::gui::project {
namespace {

using daw::core::looping::LoopRegion;
using daw::core::looping::LoopSyncMode;
using daw::core::midi::MidiCcEvent;
using daw::core::midi::MidiNoteEvent;
using daw::core::project::TrackKind;
using daw::core::tempo::TempoCurveType;
using daw::core::tempo::TempoPoint;
using daw::core::tempo::TimeSignaturePoint;
using daw::core::plugin_host::PluginDescriptor;
using daw::core::warping::WarpMarker;
using daw::core::warping::WarpMode;
using daw::gui::arrangement::ArrangementClip;
using daw::gui::arrangement::ArrangementMidiClip;
using daw::gui::arrangement::ArrangementPluginInsert;
using daw::gui::arrangement::ArrangementTrack;

void appendBytes(std::vector<std::uint8_t>& out, const void* data, std::size_t size) {
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    out.insert(out.end(), bytes, bytes + size);
}

template <typename T>
void appendValue(std::vector<std::uint8_t>& out, T value) {
    appendBytes(out, &value, sizeof(value));
}

// Minimal mono 16-bit PCM WAV, just enough for loadWavFile() to accept it.
std::vector<std::uint8_t> buildMonoPcm16Wav(std::uint32_t sampleRate, const std::vector<std::int16_t>& samples) {
    const std::uint16_t bitsPerSample = 16;
    const std::uint16_t blockAlign = bitsPerSample / 8;
    const std::uint32_t byteRate = sampleRate * blockAlign;
    const auto dataSize = static_cast<std::uint32_t>(samples.size() * sizeof(std::int16_t));
    const std::uint32_t riffSize = 4 + (8 + 16) + (8 + dataSize);

    std::vector<std::uint8_t> bytes;
    appendBytes(bytes, "RIFF", 4);
    appendValue(bytes, riffSize);
    appendBytes(bytes, "WAVE", 4);
    appendBytes(bytes, "fmt ", 4);
    appendValue<std::uint32_t>(bytes, 16);
    appendValue<std::uint16_t>(bytes, 1);
    appendValue<std::uint16_t>(bytes, 1);
    appendValue(bytes, sampleRate);
    appendValue(bytes, byteRate);
    appendValue(bytes, blockAlign);
    appendValue(bytes, bitsPerSample);
    appendBytes(bytes, "data", 4);
    appendValue(bytes, dataSize);
    for (std::int16_t sample : samples) {
        appendValue(bytes, sample);
    }
    return bytes;
}

class ProjectFileTest : public ::testing::Test {
protected:
    void TearDown() override {
        for (const auto& path : pathsToClean_) {
            std::filesystem::remove(path);
        }
    }

    std::string tempPath(const char* name) {
        const auto path = (std::filesystem::temp_directory_path() / name).string();
        pathsToClean_.push_back(path);
        return path;
    }

    std::string writeWavFixture(const char* name) {
        const auto path = tempPath(name);
        const auto bytes = buildMonoPcm16Wav(44100, {0, 1000, -1000, 500});
        std::ofstream file(path, std::ios::binary);
        file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        return path;
    }

    std::vector<std::string> pathsToClean_;
};

ProjectData makeSampleProjectData(const std::string& wavPath) {
    ProjectData data;
    data.name = "My Song";
    data.swingPercent = 62.5f;
    data.loopEnabled = true;
    data.loopStartSeconds = 1.5;
    data.loopEndSeconds = 5.25;

    data.tempoMap.movePoint(0, TempoPoint{0.0, 100.0, TempoCurveType::Jump});
    data.tempoMap.insertPoint(TempoPoint{16.0, 140.0, TempoCurveType::Ramp});

    data.timeSignatureMap.movePoint(0, TimeSignaturePoint{0, 3, 4});
    data.timeSignatureMap.insertPoint(TimeSignaturePoint{8, 7, 8});

    ArrangementTrack audioTrack;
    audioTrack.name = "Drums";
    audioTrack.kind = TrackKind::Audio;
    audioTrack.numChannels = 2;

    ArrangementClip clip;
    clip.label = "Loop de Batteria";
    clip.sourcePath = wavPath;
    clip.clip.startPositionSeconds = 2.0;
    clip.clip.sourceOffsetSeconds = 0.25;
    clip.clip.sourceLengthSeconds = 3.5;
    clip.clip.warpEnabled = true;
    clip.clip.warpMarkers.stretchMode = WarpMode::Texture;
    clip.clip.warpMarkers.setMarkers({WarpMarker{0.0, 0.0}, WarpMarker{1.0, 2.0}});
    clip.clip.pitchSemitones = -3.5;
    clip.clip.loopEnabled = true;
    clip.clip.loopRegion = LoopRegion{0.5, 2.5, LoopSyncMode::FreeSync};
    clip.clip.fadeInSeconds = 0.05;
    clip.clip.fadeOutSeconds = 0.2;
    audioTrack.clips.push_back(clip);
    data.tracks.push_back(audioTrack);

    ArrangementTrack midiTrack;
    midiTrack.name = "Bass";
    midiTrack.kind = TrackKind::Midi;
    midiTrack.numChannels = 1;

    ArrangementMidiClip midiClip;
    midiClip.clip.name = "Bassline";
    midiClip.clip.startPositionBeats = 4.0;
    midiClip.clip.lengthBeats = 8.0;
    midiClip.clip.loopEnabled = true;
    midiClip.clip.loopRegion = LoopRegion{0.0, 4.0, LoopSyncMode::BeatSync};
    midiClip.clip.notes.push_back(MidiNoteEvent{36, 100, 0, 0.0, 1.0});
    midiClip.clip.notes.push_back(MidiNoteEvent{40, 90, 1, 1.0, 0.5});
    midiClip.clip.ccEvents.push_back(MidiCcEvent{7, 127, 0, 0.0});
    midiTrack.midiClips.push_back(midiClip);
    data.tracks.push_back(midiTrack);

    return data;
}

TEST_F(ProjectFileTest, SaveThenLoadRoundTripsTracksTempoTimeSignatureLoopAndSwing) {
    const std::string wavPath = writeWavFixture("project_file_test_drums.wav");
    const std::string projectPath = tempPath("project_file_test_roundtrip.dawproj");

    const ProjectData original = makeSampleProjectData(wavPath);
    const auto saveResult = saveProjectFile(projectPath, original);
    ASSERT_TRUE(saveResult.success) << saveResult.errorMessage;

    ProjectData loaded;
    const auto loadResult = loadProjectFile(projectPath, loaded);
    ASSERT_TRUE(loadResult.success) << loadResult.errorMessage;

    EXPECT_DOUBLE_EQ(loaded.swingPercent, original.swingPercent);
    EXPECT_EQ(loaded.loopEnabled, original.loopEnabled);
    EXPECT_DOUBLE_EQ(loaded.loopStartSeconds, original.loopStartSeconds);
    EXPECT_DOUBLE_EQ(loaded.loopEndSeconds, original.loopEndSeconds);

    ASSERT_EQ(loaded.tempoMap.numPoints(), original.tempoMap.numPoints());
    for (std::size_t i = 0; i < original.tempoMap.numPoints(); ++i) {
        EXPECT_DOUBLE_EQ(loaded.tempoMap.point(i).beatPosition, original.tempoMap.point(i).beatPosition);
        EXPECT_DOUBLE_EQ(loaded.tempoMap.point(i).bpm, original.tempoMap.point(i).bpm);
        EXPECT_EQ(loaded.tempoMap.point(i).curveToNext, original.tempoMap.point(i).curveToNext);
    }

    ASSERT_EQ(loaded.timeSignatureMap.numPoints(), original.timeSignatureMap.numPoints());
    for (std::size_t i = 0; i < original.timeSignatureMap.numPoints(); ++i) {
        EXPECT_EQ(loaded.timeSignatureMap.point(i).barIndex, original.timeSignatureMap.point(i).barIndex);
        EXPECT_EQ(loaded.timeSignatureMap.point(i).numerator, original.timeSignatureMap.point(i).numerator);
        EXPECT_EQ(loaded.timeSignatureMap.point(i).denominator, original.timeSignatureMap.point(i).denominator);
    }

    ASSERT_EQ(loaded.tracks.size(), 2u);

    const ArrangementTrack& audioTrack = loaded.tracks[0];
    EXPECT_EQ(audioTrack.name, "Drums");
    EXPECT_EQ(audioTrack.kind, TrackKind::Audio);
    EXPECT_EQ(audioTrack.numChannels, 2u);
    ASSERT_EQ(audioTrack.clips.size(), 1u);

    const ArrangementClip& loadedClip = audioTrack.clips[0];
    EXPECT_EQ(loadedClip.label, "Loop de Batteria");
    EXPECT_EQ(loadedClip.sourcePath, wavPath);
    EXPECT_DOUBLE_EQ(loadedClip.clip.startPositionSeconds, 2.0);
    EXPECT_DOUBLE_EQ(loadedClip.clip.sourceOffsetSeconds, 0.25);
    ASSERT_TRUE(loadedClip.clip.sourceLengthSeconds.has_value());
    EXPECT_DOUBLE_EQ(*loadedClip.clip.sourceLengthSeconds, 3.5);
    EXPECT_TRUE(loadedClip.clip.warpEnabled);
    EXPECT_EQ(loadedClip.clip.warpMarkers.stretchMode, WarpMode::Texture);
    ASSERT_EQ(loadedClip.clip.warpMarkers.numMarkers(), 2u);
    EXPECT_DOUBLE_EQ(loadedClip.clip.warpMarkers.marker(1).audioTimeSeconds, 1.0);
    EXPECT_DOUBLE_EQ(loadedClip.clip.warpMarkers.marker(1).beatPosition, 2.0);
    EXPECT_DOUBLE_EQ(loadedClip.clip.pitchSemitones, -3.5);
    EXPECT_TRUE(loadedClip.clip.loopEnabled);
    EXPECT_DOUBLE_EQ(loadedClip.clip.loopRegion.startPosition, 0.5);
    EXPECT_DOUBLE_EQ(loadedClip.clip.loopRegion.endPosition, 2.5);
    EXPECT_EQ(loadedClip.clip.loopRegion.mode, LoopSyncMode::FreeSync);
    EXPECT_DOUBLE_EQ(loadedClip.clip.fadeInSeconds, 0.05);
    EXPECT_DOUBLE_EQ(loadedClip.clip.fadeOutSeconds, 0.2);

    // The audio was reloaded from the wav file the clip's sourcePath points to, not embedded in the project file.
    ASSERT_NE(loadedClip.clip.source, nullptr);
    EXPECT_EQ(loadedClip.clip.source->numChannels(), 1u);
    EXPECT_DOUBLE_EQ(loadedClip.clip.source->sampleRate, 44100.0);
    EXPECT_EQ(loadedClip.clip.source->numFrames(), 4u);

    const ArrangementTrack& midiTrack = loaded.tracks[1];
    EXPECT_EQ(midiTrack.name, "Bass");
    EXPECT_EQ(midiTrack.kind, TrackKind::Midi);
    ASSERT_EQ(midiTrack.midiClips.size(), 1u);

    const auto& loadedMidiClip = midiTrack.midiClips[0].clip;
    EXPECT_EQ(loadedMidiClip.name, "Bassline");
    EXPECT_DOUBLE_EQ(loadedMidiClip.startPositionBeats, 4.0);
    ASSERT_TRUE(loadedMidiClip.lengthBeats.has_value());
    EXPECT_DOUBLE_EQ(*loadedMidiClip.lengthBeats, 8.0);
    EXPECT_TRUE(loadedMidiClip.loopEnabled);
    EXPECT_EQ(loadedMidiClip.loopRegion.mode, LoopSyncMode::BeatSync);
    ASSERT_EQ(loadedMidiClip.notes.size(), 2u);
    EXPECT_EQ(loadedMidiClip.notes[0].pitch, 36);
    EXPECT_EQ(loadedMidiClip.notes[1].channel, 1);
    ASSERT_EQ(loadedMidiClip.ccEvents.size(), 1u);
    EXPECT_EQ(loadedMidiClip.ccEvents[0].controller, 7);
}

TEST_F(ProjectFileTest, LoadReportsFailureForMissingFile) {
    ProjectData loaded;
    const auto result = loadProjectFile(tempPath("project_file_test_missing.dawproj"), loaded);
    EXPECT_FALSE(result.success);
    EXPECT_FALSE(result.errorMessage.empty());
}

TEST_F(ProjectFileTest, LoadReportsFailureForInvalidJson) {
    const std::string path = tempPath("project_file_test_invalid.dawproj");
    std::ofstream(path) << "{ this is not json";

    ProjectData loaded;
    const auto result = loadProjectFile(path, loaded);
    EXPECT_FALSE(result.success);
    EXPECT_FALSE(result.errorMessage.empty());
}

TEST_F(ProjectFileTest, AudioClipWithMissingSourceFileStillLoadsAndReportsAWarningWithoutTouchingTheLabel) {
    const std::string missingWavPath = tempPath("project_file_test_never_written.wav");
    const std::string projectPath = tempPath("project_file_test_missing_source.dawproj");

    ProjectData data;
    ArrangementTrack track;
    track.kind = TrackKind::Audio;
    ArrangementClip clip;
    clip.label = "Original Label";
    clip.sourcePath = missingWavPath;
    track.clips.push_back(clip);
    data.tracks.push_back(track);

    ASSERT_TRUE(saveProjectFile(projectPath, data).success);

    ProjectData loaded;
    const auto result = loadProjectFile(projectPath, loaded);
    ASSERT_TRUE(result.success) << result.errorMessage;

    ASSERT_EQ(loaded.tracks.size(), 1u);
    ASSERT_EQ(loaded.tracks[0].clips.size(), 1u);
    const ArrangementClip& reloadedClip = loaded.tracks[0].clips[0];
    EXPECT_EQ(reloadedClip.clip.source, nullptr);
    // The user's label must survive a transient I/O failure untouched: overwriting it here would
    // permanently destroy it the next time the project is saved. The failure is reported through
    // ProjectIoResult::warnings instead.
    EXPECT_EQ(reloadedClip.label, "Original Label");
    ASSERT_EQ(result.warnings.size(), 1u);
    EXPECT_NE(result.warnings.front().find("Original Label"), std::string::npos);
}

TEST_F(ProjectFileTest, AudioClipWithEmptySourcePathIsNotReloadedAndKeepsItsLabel) {
    const std::string projectPath = tempPath("project_file_test_no_source.dawproj");

    ProjectData data;
    ArrangementTrack track;
    track.kind = TrackKind::Audio;
    ArrangementClip clip;
    clip.label = "Tono generato";
    track.clips.push_back(clip);
    data.tracks.push_back(track);

    ASSERT_TRUE(saveProjectFile(projectPath, data).success);

    ProjectData loaded;
    ASSERT_TRUE(loadProjectFile(projectPath, loaded).success);

    ASSERT_EQ(loaded.tracks[0].clips.size(), 1u);
    EXPECT_EQ(loaded.tracks[0].clips[0].label, "Tono generato");
    EXPECT_EQ(loaded.tracks[0].clips[0].clip.source, nullptr);
}

TEST_F(ProjectFileTest, PluginInsertChainRoundTripsThroughSaveAndLoad) {
    const std::string projectPath = tempPath("project_file_test_insert_chain.dawproj");

    ProjectData data;
    ArrangementTrack track;
    track.kind = TrackKind::Audio;

    ArrangementPluginInsert activeInsert;
    activeInsert.descriptor.uniqueId = "{11111111-2222-3333-4444-555555555555}";
    activeInsert.descriptor.name = "Delayer";
    activeInsert.descriptor.vendor = "Acme Plugins";
    // Exercises the UTF-8 round trip through toUtf8String()/toNativePath() for a non-ASCII path.
    activeInsert.descriptor.path = std::filesystem::path(L"C:/VST3/Caf\u00e9 Delay.vst3");
    activeInsert.bypassed = false;
    track.insertChain.push_back(activeInsert);

    ArrangementPluginInsert bypassedInsert;
    bypassedInsert.descriptor.uniqueId = "{66666666-7777-8888-9999-000000000000}";
    bypassedInsert.descriptor.name = "Squasher";
    bypassedInsert.descriptor.vendor = "Acme Plugins";
    bypassedInsert.descriptor.path = std::filesystem::path("C:/VST3/Squasher.vst3");
    bypassedInsert.bypassed = true;
    track.insertChain.push_back(bypassedInsert);

    data.tracks.push_back(track);

    ASSERT_TRUE(saveProjectFile(projectPath, data).success);

    ProjectData loaded;
    const auto result = loadProjectFile(projectPath, loaded);
    ASSERT_TRUE(result.success) << result.errorMessage;
    EXPECT_TRUE(result.warnings.empty());

    ASSERT_EQ(loaded.tracks.size(), 1u);
    ASSERT_EQ(loaded.tracks[0].insertChain.size(), 2u);

    const ArrangementPluginInsert& loadedActive = loaded.tracks[0].insertChain[0];
    EXPECT_EQ(loadedActive.descriptor.uniqueId, activeInsert.descriptor.uniqueId);
    EXPECT_EQ(loadedActive.descriptor.name, activeInsert.descriptor.name);
    EXPECT_EQ(loadedActive.descriptor.vendor, activeInsert.descriptor.vendor);
    EXPECT_EQ(loadedActive.descriptor.path, activeInsert.descriptor.path);
    EXPECT_FALSE(loadedActive.bypassed);

    const ArrangementPluginInsert& loadedBypassed = loaded.tracks[0].insertChain[1];
    EXPECT_EQ(loadedBypassed.descriptor.uniqueId, bypassedInsert.descriptor.uniqueId);
    EXPECT_TRUE(loadedBypassed.bypassed);
}

TEST_F(ProjectFileTest, LoadSkipsAnIncompletePluginInsertEntryAndReportsAWarning) {
    const std::string path = tempPath("project_file_test_incomplete_insert.dawproj");
    std::ofstream(path) << R"({
        "formatVersion": 1,
        "tracks": [{
            "name": "t", "kind": "audio", "numChannels": 2,
            "clips": [], "midiClips": [],
            "insertChain": [{"name": "No uniqueId or path"}]
        }]
    })";

    ProjectData loaded;
    const auto result = loadProjectFile(path, loaded);
    ASSERT_TRUE(result.success) << result.errorMessage;
    ASSERT_EQ(loaded.tracks.size(), 1u);
    EXPECT_TRUE(loaded.tracks[0].insertChain.empty());
    EXPECT_EQ(result.warnings.size(), 1u);
}

TEST_F(ProjectFileTest, LoadRejectsAFileFormatNewerThanSupported) {
    const std::string path = tempPath("project_file_test_future_version.dawproj");
    std::ofstream(path) << R"({"formatVersion": 999, "tracks": []})";

    ProjectData loaded;
    const auto result = loadProjectFile(path, loaded);
    EXPECT_FALSE(result.success);
    EXPECT_FALSE(result.errorMessage.empty());
}

TEST_F(ProjectFileTest, LoadClampsANonPositiveBpmInsteadOfProducingNaN) {
    const std::string path = tempPath("project_file_test_zero_bpm.dawproj");
    std::ofstream(path) << R"({
        "formatVersion": 1,
        "tempo": {"points": [{"beatPosition": 0.0, "bpm": 0.0, "curveToNext": "jump"}]},
        "tracks": []
    })";

    ProjectData loaded;
    ASSERT_TRUE(loadProjectFile(path, loaded).success);

    ASSERT_GE(loaded.tempoMap.numPoints(), 1u);
    EXPECT_GT(loaded.tempoMap.point(0).bpm, 0.0);
    EXPECT_TRUE(std::isfinite(loaded.tempoMap.beatToSeconds(4.0)));
}

TEST_F(ProjectFileTest, LoadClampsAnOutOfRangeChannelCountInsteadOfRiskingAHugeAllocation) {
    const std::string path = tempPath("project_file_test_negative_channels.dawproj");
    std::ofstream(path) << R"({
        "formatVersion": 1,
        "tracks": [{"name": "t", "kind": "audio", "numChannels": -1, "clips": [], "midiClips": []}]
    })";

    ProjectData loaded;
    ASSERT_TRUE(loadProjectFile(path, loaded).success);

    ASSERT_EQ(loaded.tracks.size(), 1u);
    // -1 read as an unsigned channel count would wrap around to ~4.3 billion (reproduced against
    // the pre-fix code): clamp into a plausible range instead of trusting the file.
    EXPECT_GE(loaded.tracks[0].numChannels, 1u);
    EXPECT_LE(loaded.tracks[0].numChannels, 64u);
}

TEST_F(ProjectFileTest, LoadFallsBackToDefaultsForNonFiniteNumberFieldsInsteadOfFailingTheWholeProject) {
    const std::string path = tempPath("project_file_test_null_number.dawproj");
    // "null" is what dump() writes out for a NaN/Inf double (JSON has no representation for
    // either) -- a project saved while some field had gone non-finite must still be loadable.
    std::ofstream(path) << R"({
        "formatVersion": 1,
        "tracks": [{
            "name": "t", "kind": "audio", "numChannels": 2,
            "clips": [{"label": "c", "sourcePath": "", "startPositionSeconds": null}],
            "midiClips": []
        }]
    })";

    ProjectData loaded;
    const auto result = loadProjectFile(path, loaded);
    ASSERT_TRUE(result.success) << result.errorMessage;
    ASSERT_EQ(loaded.tracks[0].clips.size(), 1u);
    EXPECT_DOUBLE_EQ(loaded.tracks[0].clips[0].clip.startPositionSeconds, 0.0);
}

TEST_F(ProjectFileTest, SaveThenLoadThenSaveAgainProducesByteIdenticalOutput) {
    const std::string wavPath = writeWavFixture("project_file_test_idempotent.wav");
    const std::string firstPath = tempPath("project_file_test_idempotent_1.dawproj");
    const std::string secondPath = tempPath("project_file_test_idempotent_2.dawproj");

    const ProjectData original = makeSampleProjectData(wavPath);
    ASSERT_TRUE(saveProjectFile(firstPath, original).success);

    ProjectData loaded;
    ASSERT_TRUE(loadProjectFile(firstPath, loaded).success);
    ASSERT_TRUE(saveProjectFile(secondPath, loaded).success);

    auto readWholeFile = [](const std::string& path) {
        std::ifstream file(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    };

    EXPECT_EQ(readWholeFile(firstPath), readWholeFile(secondPath));
}

TEST_F(ProjectFileTest, SaveDoesNotCrashOnInvalidUtf8BytesInALabelAndFailsInsteadOfTerminating) {
    const std::string path = tempPath("project_file_test_invalid_utf8_label.dawproj");

    ProjectData data;
    ArrangementTrack track;
    track.kind = TrackKind::Audio;
    ArrangementClip clip;
    // A single 0xE0 byte with no continuation bytes is not valid UTF-8. On Windows this used to
    // be reachable by loading a wav file whose path had an accented character (stem() went
    // through the ANSI codepage, not UTF-8) -- fixed separately, but the writer must never crash
    // regardless of how an invalid byte sequence ends up in a label.
    clip.label = std::string("cit") + static_cast<char>(0xE0);
    track.clips.push_back(clip);
    data.tracks.push_back(track);

    const auto result = saveProjectFile(path, data);
    EXPECT_FALSE(result.success);
    EXPECT_FALSE(result.errorMessage.empty());
}

}
}
