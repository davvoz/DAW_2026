#include "infrastructure/filesystem/wav_file.hpp"

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

#include <gtest/gtest.h>

namespace daw::infrastructure::filesystem {
namespace {

using daw::core::clip::AudioSampleBuffer;

void appendBytes(std::vector<std::uint8_t>& out, const void* data, std::size_t size) {
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    out.insert(out.end(), bytes, bytes + size);
}

template <typename T>
void appendValue(std::vector<std::uint8_t>& out, T value) {
    appendBytes(out, &value, sizeof(value));
}

// Builds a minimal canonical 16-bit PCM WAV file's bytes from raw int16
// samples (interleaved).
std::vector<std::uint8_t> buildPcm16Wav(std::uint16_t numChannels, std::uint32_t sampleRate,
                                         const std::vector<std::int16_t>& interleavedSamples) {
    const std::uint16_t bitsPerSample = 16;
    const std::uint16_t blockAlign = static_cast<std::uint16_t>(numChannels * bitsPerSample / 8);
    const std::uint32_t byteRate = sampleRate * blockAlign;
    const auto dataSize = static_cast<std::uint32_t>(interleavedSamples.size() * sizeof(std::int16_t));
    const std::uint32_t riffSize = 4 + (8 + 16) + (8 + dataSize);

    std::vector<std::uint8_t> bytes;
    appendBytes(bytes, "RIFF", 4);
    appendValue(bytes, riffSize);
    appendBytes(bytes, "WAVE", 4);

    appendBytes(bytes, "fmt ", 4);
    appendValue<std::uint32_t>(bytes, 16);
    appendValue<std::uint16_t>(bytes, 1);  // PCM
    appendValue(bytes, numChannels);
    appendValue(bytes, sampleRate);
    appendValue(bytes, byteRate);
    appendValue(bytes, blockAlign);
    appendValue(bytes, bitsPerSample);

    appendBytes(bytes, "data", 4);
    appendValue(bytes, dataSize);
    for (std::int16_t sample : interleavedSamples) {
        appendValue(bytes, sample);
    }
    return bytes;
}

class WavFileTest : public ::testing::Test {
protected:
    void TearDown() override {
        if (!path_.empty()) {
            std::filesystem::remove(path_);
        }
    }

    std::string writeTempFile(const std::vector<std::uint8_t>& bytes, const char* name) {
        path_ = (std::filesystem::temp_directory_path() / name).string();
        std::ofstream file(path_, std::ios::binary);
        file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        return path_;
    }

    std::string path_;
};

TEST_F(WavFileTest, ParsesMonoPcm16SamplesExactly) {
    // int16 extremes plus zero: -32768 -> -1.0, 32767 -> ~0.99997, 0 -> 0.0.
    const auto bytes = buildPcm16Wav(1, 44100, {-32768, 0, 32767});
    const std::string path = writeTempFile(bytes, "wav_file_test_mono.wav");

    AudioSampleBuffer buffer;
    std::string error;
    ASSERT_TRUE(loadWavFile(path, buffer, error)) << error;

    EXPECT_EQ(buffer.numChannels(), 1u);
    EXPECT_DOUBLE_EQ(buffer.sampleRate, 44100.0);
    ASSERT_EQ(buffer.numFrames(), 3u);
    EXPECT_FLOAT_EQ(buffer.channels[0][0], -1.0f);
    EXPECT_FLOAT_EQ(buffer.channels[0][1], 0.0f);
    EXPECT_NEAR(buffer.channels[0][2], 1.0f, 1e-4f);
}

TEST_F(WavFileTest, DeinterleavesStereoSamplesIntoSeparateChannels) {
    // Frame 0: L=16384(0.5), R=-16384(-0.5). Frame 1: L=8192(0.25), R=0.
    const auto bytes = buildPcm16Wav(2, 48000, {16384, -16384, 8192, 0});
    const std::string path = writeTempFile(bytes, "wav_file_test_stereo.wav");

    AudioSampleBuffer buffer;
    std::string error;
    ASSERT_TRUE(loadWavFile(path, buffer, error)) << error;

    EXPECT_EQ(buffer.numChannels(), 2u);
    ASSERT_EQ(buffer.numFrames(), 2u);
    EXPECT_NEAR(buffer.channels[0][0], 0.5f, 1e-4f);
    EXPECT_NEAR(buffer.channels[1][0], -0.5f, 1e-4f);
    EXPECT_NEAR(buffer.channels[0][1], 0.25f, 1e-4f);
    EXPECT_FLOAT_EQ(buffer.channels[1][1], 0.0f);
}

TEST_F(WavFileTest, MissingFileFailsWithAnError) {
    AudioSampleBuffer buffer;
    std::string error;
    EXPECT_FALSE(loadWavFile("this_file_does_not_exist.wav", buffer, error));
    EXPECT_FALSE(error.empty());
}

TEST_F(WavFileTest, RejectsAFileThatIsNotRiffWave) {
    std::vector<std::uint8_t> bytes;
    appendBytes(bytes, "NOPE", 4);
    appendValue<std::uint32_t>(bytes, 0);
    appendBytes(bytes, "JUNK", 4);
    const std::string path = writeTempFile(bytes, "wav_file_test_invalid.wav");

    AudioSampleBuffer buffer;
    std::string error;
    EXPECT_FALSE(loadWavFile(path, buffer, error));
    EXPECT_FALSE(error.empty());
}

}  // namespace
}  // namespace daw::infrastructure::filesystem
