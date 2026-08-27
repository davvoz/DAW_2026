#include "infrastructure/plugin_formats/vst3/vst3_plugin_host.hpp"

#include "infrastructure/plugin_formats/vst3/vst3_plugin_instance.hpp"

#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/plugprovider.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"

namespace daw::infrastructure::plugin_formats::vst3 {

namespace {

using VST3::Hosting::ClassInfo;
using VST3::Hosting::Module;

// The host context (IHostApplication) every plug-in component/controller
// is initialize()d with. A single process-wide instance is enough — VST3
// hosts commonly share one — created lazily and (re-)registered with the
// SDK's own PluginContextFactory singleton before every instantiate(),
// since PlugProvider::initialize() reads that singleton internally rather
// than taking the context as a parameter.
Steinberg::Vst::HostApplication& hostApplication() {
    static Steinberg::Vst::HostApplication app;
    return app;
}

}  // namespace

Vst3PluginHost::Vst3PluginHost() = default;
Vst3PluginHost::~Vst3PluginHost() = default;

std::shared_ptr<Module> Vst3PluginHost::loadModule(const std::filesystem::path& path, std::string& error) {
    const std::string key = path.string();
    if (const auto it = moduleCache_.find(key); it != moduleCache_.end()) {
        return it->second;
    }
    auto module = Module::create(key, error);
    if (module) {
        moduleCache_.emplace(key, module);
    }
    return module;
}

std::vector<daw::core::plugin_host::PluginDescriptor> Vst3PluginHost::scan(const std::filesystem::path& directory) {
    std::vector<daw::core::plugin_host::PluginDescriptor> result;
    std::error_code ec;
    if (!std::filesystem::exists(directory, ec) || ec) {
        return result;
    }

    for (const auto& entry : std::filesystem::directory_iterator(directory, ec)) {
        if (ec) break;
        if (entry.path().extension() != ".vst3") continue;

        std::string error;
        const auto module = loadModule(entry.path(), error);
        if (!module) continue;  // best-effort: skip unloadable candidates, scan() never throws

        for (const ClassInfo& classInfo : module->getFactory().classInfos()) {
            if (classInfo.category() != kVstAudioEffectClass) continue;

            daw::core::plugin_host::PluginDescriptor descriptor;
            descriptor.uniqueId = classInfo.ID().toString();
            descriptor.name = classInfo.name();
            descriptor.vendor = classInfo.vendor();
            descriptor.path = entry.path();
            result.push_back(std::move(descriptor));
        }
    }
    return result;
}

std::unique_ptr<daw::core::plugin_host::IPluginInstance> Vst3PluginHost::instantiate(
    const daw::core::plugin_host::PluginDescriptor& descriptor, double sampleRate,
    std::uint32_t maxBlockSizeFrames) {
    std::string error;
    const auto module = loadModule(descriptor.path, error);
    if (!module) {
        lastError_ = error;
        return nullptr;
    }

    ClassInfo foundClassInfo;
    bool found = false;
    for (const ClassInfo& classInfo : module->getFactory().classInfos()) {
        if (classInfo.category() == kVstAudioEffectClass && classInfo.ID().toString() == descriptor.uniqueId) {
            foundClassInfo = classInfo;
            found = true;
            break;
        }
    }
    if (!found) {
        lastError_ = "plug-in class '" + descriptor.uniqueId + "' not found in module " + descriptor.path.string();
        return nullptr;
    }

    Steinberg::Vst::PluginContextFactory::instance().setPluginContext(&hostApplication());

    auto provider =
        Steinberg::owned(new Steinberg::Vst::PlugProvider(module->getFactory(), foundClassInfo, /*plugIsGlobal=*/true));
    if (!provider->initialize()) {
        lastError_ = "failed to initialize component/controller for '" + descriptor.name + "'";
        return nullptr;
    }

    auto instance = Vst3PluginInstance::create(module, provider, sampleRate, maxBlockSizeFrames, lastError_);
    if (!instance) {
        return nullptr;  // lastError_ already set by create()
    }
    return instance;
}

std::string Vst3PluginHost::lastErrorMessage() const { return lastError_; }

}  // namespace daw::infrastructure::plugin_formats::vst3
