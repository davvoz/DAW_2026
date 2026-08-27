#include "infrastructure/plugin_formats/vst3/vst3_plugin_host.hpp"

#include <algorithm>
#include <filesystem>

#include <gtest/gtest.h>

// Directory of ADelay sample plug-in's built platform module
// (.../VST3/<Config>/adelay.vst3/Contents/x86_64-win/), injected by CMake
// (see tests/unit/CMakeLists.txt) from the SDK's own `adelay` target via
// $<TARGET_FILE_DIR:adelay> — a real, self-contained fixture vendored with
// the VST3 SDK itself (no third-party .vst3 file needs to exist on the
// dev/CI machine). ADelay was chosen over the SDK's other sample plug-ins
// because it has no VSTGUI dependency of its own and exposes a `delay`
// parameter that actually changes DSP output (see
// vst3_plugin_instance_test.cpp), unlike its `bypass` parameter, which the
// sample never wires into process()).
#ifndef DAW_TEST_ADELAY_MODULE_DIR
#error "DAW_TEST_ADELAY_MODULE_DIR must be defined by CMake"
#endif

namespace daw::infrastructure::plugin_formats::vst3 {
namespace {

using daw::core::plugin_host::PluginDescriptor;

// .../VST3/<Config>/adelay.vst3/Contents/x86_64-win -> .../VST3/<Config>/adelay.vst3
std::filesystem::path adelayBundlePath() {
    return std::filesystem::path(DAW_TEST_ADELAY_MODULE_DIR).parent_path().parent_path();
}

// .../VST3/<Config>/adelay.vst3 -> .../VST3/<Config>/ (what scan() takes)
std::filesystem::path adelayBundleDirectory() { return adelayBundlePath().parent_path(); }

TEST(Vst3PluginHostTest, ScanFindsAdelayWithNonEmptyMetadata) {
    Vst3PluginHost host;
    const auto descriptors = host.scan(adelayBundleDirectory());

    const auto it = std::find_if(descriptors.begin(), descriptors.end(),
                                  [](const PluginDescriptor& d) { return d.name == "ADelay"; });
    ASSERT_NE(it, descriptors.end()) << "ADelay not found among " << descriptors.size() << " scanned plug-ins";
    EXPECT_FALSE(it->uniqueId.empty());
    EXPECT_FALSE(it->vendor.empty());
    EXPECT_EQ(it->path, adelayBundlePath());
}

TEST(Vst3PluginHostTest, ScanOnMissingDirectoryReturnsEmptyWithoutThrowing) {
    Vst3PluginHost host;
    const auto descriptors = host.scan(adelayBundleDirectory() / "does-not-exist");
    EXPECT_TRUE(descriptors.empty());
}

TEST(Vst3PluginHostTest, InstantiateSucceedsWithStereoInAndOut) {
    Vst3PluginHost host;
    const auto descriptors = host.scan(adelayBundleDirectory());
    const auto it = std::find_if(descriptors.begin(), descriptors.end(),
                                  [](const PluginDescriptor& d) { return d.name == "ADelay"; });
    ASSERT_NE(it, descriptors.end());

    const auto instance = host.instantiate(*it, /*sampleRate=*/44100.0, /*maxBlockSizeFrames=*/512);
    ASSERT_NE(instance, nullptr) << host.lastErrorMessage();
    EXPECT_EQ(instance->numInputChannels(), 2u);
    EXPECT_EQ(instance->numOutputChannels(), 2u);
}

TEST(Vst3PluginHostTest, InstantiateOnUnknownDescriptorFailsWithAnErrorMessage) {
    Vst3PluginHost host;
    PluginDescriptor bogus;
    bogus.uniqueId = "not-a-real-class-id";
    bogus.name = "Bogus";
    bogus.path = adelayBundleDirectory() / "does-not-exist.vst3";

    const auto instance = host.instantiate(bogus, 44100.0, 512);
    EXPECT_EQ(instance, nullptr);
    EXPECT_FALSE(host.lastErrorMessage().empty());
}

}  // namespace
}  // namespace daw::infrastructure::plugin_formats::vst3
