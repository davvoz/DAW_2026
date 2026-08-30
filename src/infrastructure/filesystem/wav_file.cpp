#include "infrastructure/filesystem/wav_file.hpp"

#include <cstdint>
#include <cstring>
#include <fstream>
#include <vector>

#include "infrastructure/filesystem/utf8_path.hpp"

namespace daw::infrastructure::filesystem {

using daw::core::clip::AudioSampleBuffer;

bool loadWavFile(const std::string& path, AudioSampleBuffer& outBuffer, std::string& error) {
    std::ifstream file(toNativePath(path), std::ios::binary);
    if (!file) {
        error = "cannot open file";
        return false;
    }

    char riffId[4];
    std::uint32_t riffSize = 0;
    char waveId[4];
    file.read(riffId, 4);
    file.read(reinterpret_cast<char*>(&riffSize), 4);
    file.read(waveId, 4);
    if (!file || std::string(riffId, 4) != "RIFF" || std::string(waveId, 4) != "WAVE") {
        error = "not a RIFF/WAVE file";
        return false;
    }

    std::uint16_t formatTag = 0;
    std::uint16_t numChannels = 0;
    std::uint16_t bitsPerSample = 0;
    std::uint32_t sampleRate = 0;
    std::vector<std::uint8_t> dataBytes;
    bool haveFmt = false;
    bool haveData = false;

    while (file) {
        char chunkId[4];
        std::uint32_t chunkSize = 0;
        file.read(chunkId, 4);
        file.read(reinterpret_cast<char*>(&chunkSize), 4);
        if (!file) break;
        const std::string id(chunkId, 4);

        if (id == "fmt ") {
            std::vector<std::uint8_t> fmtBytes(chunkSize);
            file.read(reinterpret_cast<char*>(fmtBytes.data()), static_cast<std::streamsize>(chunkSize));
            if (fmtBytes.size() >= 16) {
                std::memcpy(&formatTag, fmtBytes.data() + 0, 2);
                std::memcpy(&numChannels, fmtBytes.data() + 2, 2);
                std::memcpy(&sampleRate, fmtBytes.data() + 4, 4);
                std::memcpy(&bitsPerSample, fmtBytes.data() + 14, 2);
            }
            if (formatTag == 0xFFFE && fmtBytes.size() >= 26) {
                std::uint16_t subFormatCode = 0;
                std::memcpy(&subFormatCode, fmtBytes.data() + 24, 2);
                formatTag = subFormatCode;
            }
            haveFmt = true;
        } else if (id == "data") {
            dataBytes.resize(chunkSize);
            file.read(reinterpret_cast<char*>(dataBytes.data()), static_cast<std::streamsize>(chunkSize));
            haveData = true;
        } else {
            file.seekg(static_cast<std::streamoff>(chunkSize), std::ios::cur);
        }
        if ((chunkSize % 2) == 1) {
            file.seekg(1, std::ios::cur);
        }
    }

    if (!haveFmt || !haveData || numChannels == 0 || bitsPerSample == 0) {
        error = "missing fmt/data chunk, or zero channels/bits";
        return false;
    }

    const std::size_t bytesPerSample = bitsPerSample / 8u;
    const std::size_t frameSize = bytesPerSample * numChannels;
    if (frameSize == 0) {
        error = "invalid frame size";
        return false;
    }
    const std::size_t numFrames = dataBytes.size() / frameSize;

    outBuffer.sampleRate = static_cast<double>(sampleRate);
    outBuffer.channels.assign(numChannels, std::vector<float>(numFrames));

    for (std::size_t frame = 0; frame < numFrames; ++frame) {
        for (std::uint16_t ch = 0; ch < numChannels; ++ch) {
            const std::uint8_t* p = dataBytes.data() + frame * frameSize + static_cast<std::size_t>(ch) * bytesPerSample;
            float sample = 0.0f;
            if (formatTag == 3 && bitsPerSample == 32) {
                std::memcpy(&sample, p, 4);
            } else if (formatTag == 1 && bitsPerSample == 16) {
                std::int16_t v = 0;
                std::memcpy(&v, p, 2);
                sample = static_cast<float>(v) / 32768.0f;
            } else if (formatTag == 1 && bitsPerSample == 24) {
                std::uint32_t uv = static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
                                    (static_cast<std::uint32_t>(p[2]) << 16);
                if ((uv & 0x00800000u) != 0u) {
                    uv |= 0xFF000000u;
                }
                std::int32_t v = 0;
                std::memcpy(&v, &uv, sizeof(v));
                sample = static_cast<float>(v) / 8388608.0f;
            } else if (formatTag == 1 && bitsPerSample == 32) {
                std::int32_t v = 0;
                std::memcpy(&v, p, 4);
                sample = static_cast<float>(v) / 2147483648.0f;
            } else if (formatTag == 1 && bitsPerSample == 8) {
                sample = (static_cast<float>(p[0]) - 128.0f) / 128.0f;
            } else {
                error = "unsupported WAV format (need PCM 8/16/24/32-bit or float32)";
                return false;
            }
            outBuffer.channels[ch][frame] = sample;
        }
    }
    return true;
}

}
