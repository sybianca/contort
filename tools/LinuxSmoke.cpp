// SPDX-License-Identifier: AGPL-3.0-only
// Linux factory discovery smoke test. Run in separate processes for CLAP and VST3.
#include <clap/clap.h>
#include <pluginterfaces/base/ipluginbase.h>
#include <dlfcn.h>
#include <cstdio>
#include <cstring>

namespace {
bool clapSmoke(void* module, const char* path) {
    auto* entry = static_cast<const clap_plugin_entry_t*>(dlsym(module, "clap_entry"));
    if (!entry || !clap_version_is_compatible(entry->clap_version) || !entry->init(path)) return false;
    auto* factory = static_cast<const clap_plugin_factory_t*>(entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
    const auto* descriptor = factory && factory->get_plugin_count(factory) == 1
        ? factory->get_plugin_descriptor(factory, 0) : nullptr;
    const bool ok = descriptor && descriptor->id && descriptor->name &&
        std::strcmp(descriptor->id, "org.confine.contort") == 0 &&
        std::strcmp(descriptor->name, "Contort") == 0;
    entry->deinit();
    return ok;
}

bool vstSmoke(void* module) {
    auto enter = reinterpret_cast<bool (*)(void*)>(dlsym(module, "ModuleEntry"));
    auto get = reinterpret_cast<Steinberg::IPluginFactory* (*)()>(dlsym(module, "GetPluginFactory"));
    auto exitModule = reinterpret_cast<bool (*)()>(dlsym(module, "ModuleExit"));
    if (!enter || !get || !exitModule || !enter(module)) return false;
    auto* factory = get();
    bool found = false;
    if (factory) {
        for (int i = 0; i < factory->countClasses(); ++i) {
            Steinberg::PClassInfo info{};
            if (factory->getClassInfo(i, &info) == Steinberg::kResultOk &&
                std::strcmp(info.category, "Audio Module Class") == 0 &&
                std::strcmp(info.name, "Contort") == 0) found = true;
        }
        factory->release();
    }
    return exitModule() && found;
}
}

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    auto* module = dlopen(argv[2], RTLD_NOW | RTLD_LOCAL);
    if (!module) {
        std::fprintf(stderr, "%s\n", dlerror());
        return 1;
    }
    bool ok = false;
    if (std::strcmp(argv[1], "clap") == 0) ok = clapSmoke(module, argv[2]);
    if (std::strcmp(argv[1], "vst3") == 0) ok = vstSmoke(module);
    dlclose(module);
    std::printf("%s discovery: %s\n", argv[1], ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
