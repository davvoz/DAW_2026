#include "gui/project/project_file.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <optional>
#include <system_error>
#include <utility>

#include <nlohmann/json.hpp>

#include "core/clip/audio_clip.hpp"
#include "core/looping/loop_region.hpp"
#include "core/midi/midi_clip.hpp"
#include "core/tempo/tempo_point.hpp"
#include "core/tempo/time_signature.hpp"
#include "core/warping/warp_marker.hpp"
#include "core/warping/warp_marker_track.hpp"
#include "core/warping/warp_mode.hpp"
#include "infrastructure/filesystem/utf8_path.hpp"
#include "infrastructure/filesystem/wav_file.hpp"

namespace daw::gui::project {

using daw::core::clip::AudioClip;
using daw::core::clip::AudioSampleBuffer;
using daw::core::looping::LoopRegion;
using daw::core::looping::LoopSyncMode;
using daw::core::midi::MidiCcEvent;
using daw::core::midi::MidiClip;
using daw::core::midi::MidiNoteEvent;
using daw::core::project::TrackKind;
using daw::core::tempo::TempoCurveType;
using daw::core::tempo::TempoMap;
using daw::core::tempo::TempoPoint;
using daw::core::tempo::TimeSignatureMap;
using daw::core::tempo::TimeSignaturePoint;
using daw::core::warping::WarpMarker;
using daw::core::warping::WarpMarkerTrack;
using daw::core::warping::WarpMode;
using daw::core::plugin_host::PluginDescriptor;
using daw::gui::arrangement::ArrangementClip;
using daw::gui::arrangement::ArrangementMidiClip;
using daw::gui::arrangement::ArrangementPluginInsert;
using daw::gui::arrangement::ArrangementTrack;
using nlohmann::json;

namespace {

constexpr int kFormatVersion = 1;
constexpr std::uint32_t kMinChannels = 1;
constexpr std::uint32_t kMaxChannels = 64;
constexpr double kMinBpm = 1.0;
constexpr double kMaxBpm = 999.0;
constexpr double kDefaultBpm = 120.0;

// Reads a numeric field defensively: missing, non-numeric, or non-finite (a NaN/Inf that was
// written out as JSON `null` by dump(), since JSON has no representation for either) all fall
// back to `fallback` instead of throwing or propagating a NaN into the loaded project -- a
// project file is untrusted input (hand-edited, corrupted, or produced by a future/buggy writer),
// and a single bad number must degrade that one field, not fail the whole load.
double numberOr(const json& j, const char* key, double fallback) {
    if (!j.contains(key)) {
        return fallback;
    }
    const auto& value = j.at(key);
    if (!value.is_number()) {
        return fallback;
    }
    const double result = value.get<double>();
    return std::isfinite(result) ? result : fallback;
}

const char* trackKindToString(TrackKind kind) {
    return kind == TrackKind::Midi ? "midi" : "audio";
}

TrackKind trackKindFromString(const std::string& text) {
    return text == "midi" ? TrackKind::Midi : TrackKind::Audio;
}

const char* warpModeToString(WarpMode mode) {
    switch (mode) {
        case WarpMode::Beats:
            return "beats";
        case WarpMode::Tones:
            return "tones";
        case WarpMode::Texture:
            return "texture";
        case WarpMode::ComplexPro:
            return "complexPro";
        case WarpMode::Complex:
        default:
            return "complex";
    }
}

WarpMode warpModeFromString(const std::string& text) {
    if (text == "beats") return WarpMode::Beats;
    if (text == "tones") return WarpMode::Tones;
    if (text == "texture") return WarpMode::Texture;
    if (text == "complexPro") return WarpMode::ComplexPro;
    return WarpMode::Complex;
}

const char* loopSyncModeToString(LoopSyncMode mode) {
    return mode == LoopSyncMode::FreeSync ? "freeSync" : "beatSync";
}

LoopSyncMode loopSyncModeFromString(const std::string& text) {
    return text == "freeSync" ? LoopSyncMode::FreeSync : LoopSyncMode::BeatSync;
}

const char* tempoCurveTypeToString(TempoCurveType type) {
    return type == TempoCurveType::Ramp ? "ramp" : "jump";
}

TempoCurveType tempoCurveTypeFromString(const std::string& text) {
    return text == "ramp" ? TempoCurveType::Ramp : TempoCurveType::Jump;
}

json loopRegionToJson(const LoopRegion& region) {
    return json{
        {"startPosition", region.startPosition},
        {"endPosition", region.endPosition},
        {"mode", loopSyncModeToString(region.mode)},
    };
}

LoopRegion loopRegionFromJson(const json& j) {
    LoopRegion region;
    region.startPosition = numberOr(j, "startPosition", LoopRegion{}.startPosition);
    region.endPosition = numberOr(j, "endPosition", LoopRegion{}.endPosition);
    region.mode = loopSyncModeFromString(j.value("mode", std::string{"beatSync"}));
    return region;
}

json audioClipToJson(const ArrangementClip& arrangementClip) {
    const AudioClip& clip = arrangementClip.clip;

    json warpMarkers = json::array();
    for (std::size_t i = 0; i < clip.warpMarkers.numMarkers(); ++i) {
        const WarpMarker& marker = clip.warpMarkers.marker(i);
        warpMarkers.push_back(json{
            {"audioTimeSeconds", marker.audioTimeSeconds},
            {"beatPosition", marker.beatPosition},
        });
    }

    return json{
        {"label", arrangementClip.label},
        {"sourcePath", arrangementClip.sourcePath},
        {"startPositionSeconds", clip.startPositionSeconds},
        {"sourceOffsetSeconds", clip.sourceOffsetSeconds},
        {"sourceLengthSeconds", clip.sourceLengthSeconds.has_value() ? json(*clip.sourceLengthSeconds) : json(nullptr)},
        {"warpEnabled", clip.warpEnabled},
        {"warpStretchMode", warpModeToString(clip.warpMarkers.stretchMode)},
        {"warpMarkers", warpMarkers},
        {"pitchSemitones", clip.pitchSemitones},
        {"loopEnabled", clip.loopEnabled},
        {"loopRegion", loopRegionToJson(clip.loopRegion)},
        {"fadeInSeconds", clip.fadeInSeconds},
        {"fadeOutSeconds", clip.fadeOutSeconds},
    };
}

ArrangementClip audioClipFromJson(const json& j, std::vector<std::string>& warnings) {
    ArrangementClip arrangementClip;
    arrangementClip.label = j.value("label", std::string{});
    arrangementClip.sourcePath = j.value("sourcePath", std::string{});

    AudioClip& clip = arrangementClip.clip;
    clip.startPositionSeconds = numberOr(j, "startPositionSeconds", 0.0);
    clip.sourceOffsetSeconds = numberOr(j, "sourceOffsetSeconds", 0.0);
    if (j.contains("sourceLengthSeconds") && j.at("sourceLengthSeconds").is_number()) {
        const double length = j.at("sourceLengthSeconds").get<double>();
        if (std::isfinite(length)) {
            clip.sourceLengthSeconds = length;
        }
    }
    clip.warpEnabled = j.value("warpEnabled", false);
    clip.warpMarkers.stretchMode = warpModeFromString(j.value("warpStretchMode", std::string{"complex"}));

    if (j.contains("warpMarkers")) {
        std::vector<WarpMarker> markers;
        for (const auto& markerJson : j.at("warpMarkers")) {
            markers.push_back(
                WarpMarker{numberOr(markerJson, "audioTimeSeconds", 0.0), numberOr(markerJson, "beatPosition", 0.0)});
        }
        clip.warpMarkers.setMarkers(std::move(markers));
    }

    clip.pitchSemitones = numberOr(j, "pitchSemitones", 0.0);
    clip.loopEnabled = j.value("loopEnabled", false);
    if (j.contains("loopRegion")) {
        clip.loopRegion = loopRegionFromJson(j.at("loopRegion"));
    }
    clip.fadeInSeconds = numberOr(j, "fadeInSeconds", 0.0);
    clip.fadeOutSeconds = numberOr(j, "fadeOutSeconds", 0.0);

    if (!arrangementClip.sourcePath.empty()) {
        auto buffer = std::make_shared<AudioSampleBuffer>();
        std::string loadError;
        if (daw::infrastructure::filesystem::loadWavFile(arrangementClip.sourcePath, *buffer, loadError)) {
            clip.source = buffer;
        } else {
            // The clip's saved label belongs to the user and must never be overwritten by a
            // transient I/O failure -- it would be destroyed for good the next time the project
            // is saved. Surface the failure as a warning instead; the clip simply has no audio
            // (syncDirtyTracks skips wiring clips with a null source, so this can never silence
            // the rest of the project).
            warnings.push_back("Audio non trovato per la clip \"" + arrangementClip.label +
                                "\" (" + arrangementClip.sourcePath + "): " + loadError);
        }
    }

    return arrangementClip;
}

json midiClipToJson(const ArrangementMidiClip& arrangementClip) {
    const MidiClip& clip = arrangementClip.clip;

    json notes = json::array();
    for (const MidiNoteEvent& note : clip.notes) {
        notes.push_back(json{
            {"pitch", note.pitch},
            {"velocity", note.velocity},
            {"channel", note.channel},
            {"startBeat", note.startBeat},
            {"durationBeats", note.durationBeats},
        });
    }

    json ccEvents = json::array();
    for (const MidiCcEvent& cc : clip.ccEvents) {
        ccEvents.push_back(json{
            {"controller", cc.controller},
            {"value", cc.value},
            {"channel", cc.channel},
            {"beat", cc.beat},
        });
    }

    return json{
        {"name", clip.name},
        {"startPositionBeats", clip.startPositionBeats},
        {"lengthBeats", clip.lengthBeats.has_value() ? json(*clip.lengthBeats) : json(nullptr)},
        {"loopEnabled", clip.loopEnabled},
        {"loopRegion", loopRegionToJson(clip.loopRegion)},
        {"notes", notes},
        {"ccEvents", ccEvents},
    };
}

ArrangementMidiClip midiClipFromJson(const json& j) {
    ArrangementMidiClip arrangementClip;
    MidiClip& clip = arrangementClip.clip;

    clip.name = j.value("name", std::string{});
    clip.startPositionBeats = numberOr(j, "startPositionBeats", 0.0);
    if (j.contains("lengthBeats") && j.at("lengthBeats").is_number()) {
        const double length = j.at("lengthBeats").get<double>();
        if (std::isfinite(length)) {
            clip.lengthBeats = length;
        }
    }
    clip.loopEnabled = j.value("loopEnabled", false);
    if (j.contains("loopRegion")) {
        clip.loopRegion = loopRegionFromJson(j.at("loopRegion"));
    }

    if (j.contains("notes")) {
        for (const auto& noteJson : j.at("notes")) {
            MidiNoteEvent note;
            note.pitch = noteJson.value("pitch", static_cast<std::uint8_t>(60));
            note.velocity = noteJson.value("velocity", static_cast<std::uint8_t>(100));
            note.channel = noteJson.value("channel", static_cast<std::uint8_t>(0));
            note.startBeat = numberOr(noteJson, "startBeat", 0.0);
            note.durationBeats = numberOr(noteJson, "durationBeats", 1.0);
            clip.notes.push_back(note);
        }
    }
    if (j.contains("ccEvents")) {
        for (const auto& ccJson : j.at("ccEvents")) {
            MidiCcEvent cc;
            cc.controller = ccJson.value("controller", static_cast<std::uint8_t>(0));
            cc.value = ccJson.value("value", static_cast<std::uint8_t>(0));
            cc.channel = ccJson.value("channel", static_cast<std::uint8_t>(0));
            cc.beat = numberOr(ccJson, "beat", 0.0);
            clip.ccEvents.push_back(cc);
        }
    }

    return arrangementClip;
}

json pluginDescriptorToJson(const PluginDescriptor& descriptor) {
    return json{
        {"uniqueId", descriptor.uniqueId},
        {"name", descriptor.name},
        {"vendor", descriptor.vendor},
        {"path", daw::infrastructure::filesystem::toUtf8String(descriptor.path)},
    };
}

// A missing/invalid uniqueId or path means the plugin can never be re-instantiated -- callers
// skip the entry (with a warning) instead of loading a dead reference that will just fail
// silently later.
std::optional<PluginDescriptor> pluginDescriptorFromJson(const json& j) {
    const std::string uniqueId = j.value("uniqueId", std::string{});
    const std::string pathUtf8 = j.value("path", std::string{});
    if (uniqueId.empty() || pathUtf8.empty()) {
        return std::nullopt;
    }
    PluginDescriptor descriptor;
    descriptor.uniqueId = uniqueId;
    descriptor.name = j.value("name", std::string{});
    descriptor.vendor = j.value("vendor", std::string{});
    descriptor.path = daw::infrastructure::filesystem::toNativePath(pathUtf8);
    return descriptor;
}

json pluginInsertToJson(const ArrangementPluginInsert& insert) {
    json j = pluginDescriptorToJson(insert.descriptor);
    j["bypassed"] = insert.bypassed;
    return j;
}

std::optional<ArrangementPluginInsert> pluginInsertFromJson(const json& j, std::vector<std::string>& warnings) {
    auto descriptor = pluginDescriptorFromJson(j);
    if (!descriptor.has_value()) {
        warnings.push_back("Voce di insert-chain incompleta ignorata (manca uniqueId o path).");
        return std::nullopt;
    }
    ArrangementPluginInsert insert;
    insert.descriptor = std::move(*descriptor);
    insert.bypassed = j.value("bypassed", false);
    return insert;
}

json trackToJson(const ArrangementTrack& track) {
    json clips = json::array();
    for (const ArrangementClip& clip : track.clips) {
        clips.push_back(audioClipToJson(clip));
    }
    json midiClips = json::array();
    for (const ArrangementMidiClip& clip : track.midiClips) {
        midiClips.push_back(midiClipToJson(clip));
    }
    json insertChain = json::array();
    for (const ArrangementPluginInsert& insert : track.insertChain) {
        insertChain.push_back(pluginInsertToJson(insert));
    }

    return json{
        {"name", track.name},
        {"kind", trackKindToString(track.kind)},
        {"numChannels", track.numChannels},
        {"clips", clips},
        {"midiClips", midiClips},
        {"insertChain", insertChain},
        {"instrument", track.instrument.has_value() ? pluginDescriptorToJson(*track.instrument) : json(nullptr)},
    };
}

ArrangementTrack trackFromJson(const json& j, std::vector<std::string>& warnings) {
    ArrangementTrack track;
    track.name = j.value("name", std::string{});
    track.kind = trackKindFromString(j.value("kind", std::string{"audio"}));

    // numChannels round-trips through JSON as a signed integer, so a corrupted/hand-edited file
    // with a negative value would otherwise wrap around to billions of channels when read as
    // unsigned and crash the audio engine trying to allocate them (Mixer::addChannel /
    // GainNode). Read signed, then clamp into a plausible range.
    const long long rawChannels = j.value("numChannels", 2LL);
    track.numChannels = static_cast<std::uint32_t>(
        std::clamp<long long>(rawChannels, static_cast<long long>(kMinChannels), static_cast<long long>(kMaxChannels)));

    if (j.contains("clips")) {
        for (const auto& clipJson : j.at("clips")) {
            track.clips.push_back(audioClipFromJson(clipJson, warnings));
        }
    }
    if (j.contains("midiClips")) {
        for (const auto& clipJson : j.at("midiClips")) {
            track.midiClips.push_back(midiClipFromJson(clipJson));
        }
    }
    if (j.contains("insertChain")) {
        for (const auto& insertJson : j.at("insertChain")) {
            if (auto insert = pluginInsertFromJson(insertJson, warnings); insert.has_value()) {
                track.insertChain.push_back(std::move(*insert));
            }
        }
    }
    if (j.contains("instrument") && !j.at("instrument").is_null()) {
        track.instrument = pluginDescriptorFromJson(j.at("instrument"));
        if (!track.instrument.has_value()) {
            warnings.push_back("Strumento della traccia \"" + track.name + "\" ignorato (manca uniqueId o path).");
        }
    }

    return track;
}

json tempoMapToJson(const TempoMap& tempoMap) {
    json points = json::array();
    for (std::size_t i = 0; i < tempoMap.numPoints(); ++i) {
        const TempoPoint& point = tempoMap.point(i);
        points.push_back(json{
            {"beatPosition", point.beatPosition},
            {"bpm", point.bpm},
            {"curveToNext", tempoCurveTypeToString(point.curveToNext)},
        });
    }
    return json{{"points", points}};
}

TempoMap tempoMapFromJson(const json& j) {
    TempoMap tempoMap;
    if (j.contains("points")) {
        const auto& points = j.at("points");
        for (std::size_t i = 0; i < points.size(); ++i) {
            const auto& pointJson = points[i];
            // bpm <= 0 (or non-finite) makes TempoMap::beatToSeconds()/secondsToBeat() produce
            // NaN, which then poisons every clip position computed from it -- clamp instead of
            // trusting the file.
            const double bpm = std::clamp(numberOr(pointJson, "bpm", kDefaultBpm), kMinBpm, kMaxBpm);
            TempoPoint point{
                numberOr(pointJson, "beatPosition", 0.0),
                bpm,
                tempoCurveTypeFromString(pointJson.value("curveToNext", std::string{"jump"})),
            };
            if (i == 0) {
                tempoMap.movePoint(0, point);
            } else {
                tempoMap.insertPoint(point);
            }
        }
    }
    return tempoMap;
}

json timeSignatureMapToJson(const TimeSignatureMap& timeSignatureMap) {
    json points = json::array();
    for (std::size_t i = 0; i < timeSignatureMap.numPoints(); ++i) {
        const TimeSignaturePoint& point = timeSignatureMap.point(i);
        points.push_back(json{
            {"barIndex", point.barIndex},
            {"numerator", point.numerator},
            {"denominator", point.denominator},
        });
    }
    return json{{"points", points}};
}

TimeSignatureMap timeSignatureMapFromJson(const json& j) {
    TimeSignatureMap timeSignatureMap;
    if (j.contains("points")) {
        const auto& points = j.at("points");
        for (std::size_t i = 0; i < points.size(); ++i) {
            const auto& pointJson = points[i];
            TimeSignaturePoint point{
                pointJson.value("barIndex", static_cast<std::int64_t>(0)),
                std::clamp(pointJson.value("numerator", 4u), 1u, 255u),
                std::clamp(pointJson.value("denominator", 4u), 1u, 255u),
            };
            if (i == 0) {
                timeSignatureMap.movePoint(0, point);
            } else {
                timeSignatureMap.insertPoint(point);
            }
        }
    }
    return timeSignatureMap;
}

}

ProjectIoResult saveProjectFile(const std::string& path, const ProjectData& data) {
    try {
        json tracks = json::array();
        for (const ArrangementTrack& track : data.tracks) {
            tracks.push_back(trackToJson(track));
        }

        const json root{
            {"formatVersion", kFormatVersion},
            {"name", data.name},
            {"tempo", tempoMapToJson(data.tempoMap)},
            {"timeSignature", timeSignatureMapToJson(data.timeSignatureMap)},
            {"loop",
             json{
                 {"enabled", data.loopEnabled},
                 {"startSeconds", data.loopStartSeconds},
                 {"endSeconds", data.loopEndSeconds},
             }},
            {"swingPercent", data.swingPercent},
            {"tracks", tracks},
        };
        const std::string serialized = root.dump(2);

        // Write to a temp file and rename into place (atomic on NTFS) instead of truncating the
        // existing project file directly: a crash, a full disk, or an exception partway through
        // must never leave the user with neither the old project nor a complete new one.
        const std::filesystem::path finalPath = daw::infrastructure::filesystem::toNativePath(path);
        std::filesystem::path tmpPath = finalPath;
        tmpPath += ".tmp";

        {
            std::ofstream out(tmpPath, std::ios::binary);
            if (!out) {
                return ProjectIoResult{false, "Impossibile creare il file temporaneo: " + path, {}};
            }
            out << serialized;
            out.close();
            if (!out) {
                std::error_code removeEc;
                std::filesystem::remove(tmpPath, removeEc);
                return ProjectIoResult{false, "Scrittura fallita (disco pieno?): " + path, {}};
            }
        }

        std::error_code renameEc;
        std::filesystem::rename(tmpPath, finalPath, renameEc);
        if (renameEc) {
            std::error_code removeEc;
            std::filesystem::remove(tmpPath, removeEc);
            return ProjectIoResult{false, "Impossibile sostituire il file di progetto: " + renameEc.message(), {}};
        }

        return ProjectIoResult{true, {}, {}};
    } catch (const std::exception& e) {
        // nlohmann::json::dump() throws type_error.316 if any string in the tree (e.g. a clip
        // label derived from a filename) is not valid UTF-8 -- catch broadly here so a save
        // failure is reported through the normal error path instead of terminating the process.
        return ProjectIoResult{false, std::string{"Salvataggio fallito: "} + e.what(), {}};
    }
}

ProjectIoResult loadProjectFile(const std::string& path, ProjectData& outData) {
    std::ifstream in(daw::infrastructure::filesystem::toNativePath(path), std::ios::binary);
    if (!in) {
        return ProjectIoResult{false, "Impossibile aprire il file: " + path, {}};
    }

    json root;
    try {
        in >> root;
    } catch (const std::exception& e) {
        return ProjectIoResult{false, std::string{"JSON non valido: "} + e.what(), {}};
    }

    try {
        const int fileVersion = root.value("formatVersion", 1);
        if (fileVersion > kFormatVersion) {
            return ProjectIoResult{false,
                                    "Il file e' stato salvato da una versione piu' recente (formato v" +
                                        std::to_string(fileVersion) + ", questa build supporta fino a v" +
                                        std::to_string(kFormatVersion) + ").",
                                    {}};
        }

        ProjectData data;
        std::vector<std::string> warnings;
        data.name = root.value("name", std::string{"Untitled"});
        if (root.contains("tempo")) {
            data.tempoMap = tempoMapFromJson(root.at("tempo"));
        }
        if (root.contains("timeSignature")) {
            data.timeSignatureMap = timeSignatureMapFromJson(root.at("timeSignature"));
        }
        if (root.contains("loop")) {
            const auto& loop = root.at("loop");
            data.loopEnabled = loop.value("enabled", false);
            data.loopStartSeconds = numberOr(loop, "startSeconds", 0.0);
            data.loopEndSeconds = numberOr(loop, "endSeconds", 0.0);
        }
        data.swingPercent = static_cast<float>(numberOr(root, "swingPercent", 50.0));

        if (root.contains("tracks")) {
            for (const auto& trackJson : root.at("tracks")) {
                data.tracks.push_back(trackFromJson(trackJson, warnings));
            }
        }

        outData = std::move(data);
        return ProjectIoResult{true, {}, std::move(warnings)};
    } catch (const std::exception& e) {
        return ProjectIoResult{false, std::string{"Formato progetto non valido: "} + e.what(), {}};
    }
}

}
