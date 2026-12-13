// ABI prefix based on Mod Loader's public-domain C plugin interface
// https://github.com/thelink2012/modloader/blob/master/include/modloader/modloader.h
#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string_view>

int StartAddonClothing(const std::filesystem::path& loaderDirectory);

namespace {
struct Loader {
    const char* paths[6];
    std::uint32_t reserved[4];
    std::uint8_t state[4];
    void (__cdecl* log)(const char*, ...);
};

struct Plugin;
struct File {
    std::uint32_t flags;
    const char* path;
    std::uint8_t end, relative, filename, extension;
    std::uint32_t hash, reserved;
    void* owner;
    std::uint64_t size, time, behaviour;
};
using Message = const char* (__cdecl*)(Plugin*);
using Event = int (__cdecl*)(Plugin*);
using Detect = int (__cdecl*)(Plugin*, File*);
using FileEvent = int (__cdecl*)(Plugin*, const File*);
struct Plugin {
    std::uint8_t major, minor, revision, pad;
    void *context, *module;
    const char *name, *author, *version;
    Loader* loader;
    std::uint8_t started, padding[3];
    void* userData;
    const char** extensions;
    std::size_t extensionCount;
    int priority;
    Message getAuthor, getVersion;
    Event onStartup, onShutdown;
    Detect getBehaviour;
    FileEvent install, reinstall, uninstall;
};
static_assert(offsetof(Loader, log) == 44);
static_assert(offsetof(Plugin, onStartup) == 56);
static_assert(offsetof(Plugin, getBehaviour) == 64 && offsetof(File, behaviour) == 40);

const char* Author(Plugin*) { return "Addon Clothing"; }
const char* Version(Plugin*) { return "2.9"; }

int Start(Plugin* plugin) {
    try {
        wchar_t path[MAX_PATH];
        const auto len = GetModuleFileNameW(static_cast<HMODULE>(plugin->module), path, MAX_PATH);
        if (len && len < MAX_PATH) {
            const auto pluginDirectory = std::filesystem::path(path).parent_path();
            const auto loaderDirectory = pluginDirectory.parent_path().parent_path().parent_path();
            const auto result = StartAddonClothing(loaderDirectory);
            plugin->loader->log("Addon Clothing automatic startup returned %d", result);
            return result;
        }
    } catch (const std::exception&) { }
    plugin->loader->log("Addon Clothing could not locate its Mod Loader folder");
    return 1;
}

int FindInputFolder(Plugin*, File* file) {
    if (!(file->flags & 1) || file->relative >= file->end) return 0;
    const std::string_view path(file->path, file->end);
    const auto parentPath = path.substr(0, file->relative);
    const auto parentEnd = parentPath.find_last_not_of("/\\");
    if (parentEnd == std::string_view::npos) return 0;
    const auto parent = parentPath.substr(0, parentEnd + 1);
    const auto owner = parent.substr(parent.find_last_of("/\\") + 1);
    if (owner != "addon clothing") return 0;
    const auto relative = path.substr(file->relative);
    const auto folder = relative.substr(0, relative.find_last_not_of("/\\") + 1);
    if (folder == "roupas") file->behaviour = 1;
    else if (folder == "clothes") file->behaviour = 2;
    else return 0;
    // Mod Loader stops descending into a directory handled by a plugin.
    return 1;
}

int KeepInputFolder(Plugin*, const File*) { return 0; }
}

extern "C" __declspec(dllexport) void __cdecl GetLoaderVersion(std::uint8_t* major, std::uint8_t* minor, std::uint8_t* revision) {
    *major = 0;
    *minor = 3;
    *revision = 10;
}

extern "C" __declspec(dllexport) void __cdecl GetPluginData(Plugin* data) {
    data->major = 0; data->minor = 3; data->revision = 10;
    data->extensions = nullptr;
    data->extensionCount = 0;
    data->getAuthor = &Author;
    data->getVersion = &Version;
    data->onStartup = &Start;
    data->getBehaviour = &FindInputFolder;
    data->install = &KeepInputFolder;
    data->reinstall = &KeepInputFolder;
    data->uninstall = &KeepInputFolder;
}
