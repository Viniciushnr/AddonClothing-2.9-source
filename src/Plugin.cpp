#include "Engine.hpp"

#include <cstdio>
#include <cstring>

namespace clothing {
std::filesystem::path root;
std::filesystem::path modLoaderRoot;
StatsFn origStats;
InputFn origInput;
SaveFn origSave;
LoadFn origLoad;

void Log(const char* message) {
    const auto path = modLoaderRoot / L"Addon Clothing/AddonClothing.log";
    if (FILE* f = _wfopen(path.c_str(), L"a")) {
        std::fprintf(f, "%s\n", message);
        std::fclose(f);
    }
}

namespace {
using Byte = unsigned char;
struct Hook {
    std::uintptr_t address, replacement;
    const Byte* expected;
    unsigned length;
    std::uintptr_t* original;
    bool allowJump{};
};

std::uintptr_t originalStats{}, originalInput{}, originalSave{}, originalLoad{};
constexpr Byte stats[]{0x83,0xEC,0x10,0x53,0x57}, input[]{0xA0,0xE2,0x82,0xBA,0},
    save[]{0x81,0xEC,0x38,0x01,0,0}, load[]{0x8B,0x44,0x24,4,0x81,0xEC,0x7C,2,0,0};
constexpr Byte pricesScript[]{0xE8,0x81,0xCD,2,0}, pricesShop[]{0xE8,0x8C,0xFB,0xFF,0xFF};
constexpr Byte saveShopping[]{0xE8,0x58,0x28,0,0};
constexpr Byte overlayClothing[]{0xE8,0xCB,0xF7,0xFF,0xFF};

void WriteBranch(Byte* slot, Byte opcode, std::uintptr_t target) {
    const auto rel = target - (reinterpret_cast<std::uintptr_t>(slot) + 5);
    slot[0] = opcode;
    std::memcpy(slot + 1, &rel, 4);
}

bool InstallHooks() {
    Hook hooks[] = {
        {0x49B6A0, reinterpret_cast<std::uintptr_t>(&ReadStats), stats, sizeof(stats), &originalStats},
        {0x580800, reinterpret_cast<std::uintptr_t>(&MenuInput), input, sizeof(input), &originalInput},
        {0x5D13E0, reinterpret_cast<std::uintptr_t>(&SaveGame), save, sizeof(save), &originalSave, true},
        {0x5D17B0, reinterpret_cast<std::uintptr_t>(&LoadGame), load, sizeof(load), &originalLoad, true},
        {0x46EB4A, reinterpret_cast<std::uintptr_t>(&ReadScriptPrices), pricesScript, sizeof(pricesScript), nullptr},
        {0x49BD3F, reinterpret_cast<std::uintptr_t>(&ReadPrices), pricesShop, sizeof(pricesShop), nullptr},
        {0x5D1583, reinterpret_cast<std::uintptr_t>(&SaveShopping), saveShopping, sizeof(saveShopping), nullptr},
        {0x5A5FE0, reinterpret_cast<std::uintptr_t>(&OverlayClothing), overlayClothing, sizeof(overlayClothing), nullptr},
    };
    for (auto& h : hooks) {
        const auto* current = reinterpret_cast<const Byte*>(h.address);
        if (!std::memcmp(current, h.expected, h.length)) continue;
        if (h.allowJump && current[0] == 0xE9) {
            std::int32_t offset;
            std::memcpy(&offset, current + 1, sizeof(offset));
            const auto target = h.address + 5 + offset;
            MEMORY_BASIC_INFORMATION info{};
            if (target != h.address && VirtualQuery(reinterpret_cast<void*>(target), &info, sizeof(info)) &&
                info.State == MEM_COMMIT && (info.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))) {
                *h.original = target;
                h.length = 5;
                h.expected = nullptr;
                continue;
            }
        }
        char msg[100];
        std::snprintf(msg, sizeof(msg), "hook conflict or unknown build at %08lx", static_cast<unsigned long>(h.address));
        Log(msg);
        return false;
    }

    auto* code = static_cast<Byte*>(VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    if (!code) return false;
    auto* cursor = code;
    for (const auto& h : hooks) {
        if (!h.original || !h.expected) continue;
        std::memcpy(cursor, h.expected, h.length);
        WriteBranch(cursor + h.length, 0xE9, h.address + h.length);
        *h.original = reinterpret_cast<std::uintptr_t>(cursor);
        cursor += h.length + 5;
    }
    DWORD prot;
    if (!VirtualProtect(code, 4096, PAGE_EXECUTE_READ, &prot)) { VirtualFree(code, 0, MEM_RELEASE); return false; }
    FlushInstructionCache(GetCurrentProcess(), code, cursor - code);
    origStats = reinterpret_cast<StatsFn>(originalStats);
    origInput = reinterpret_cast<InputFn>(originalInput);
    origSave = reinterpret_cast<SaveFn>(originalSave);
    origLoad = reinterpret_cast<LoadFn>(originalLoad);

    DWORD previous[std::size(hooks)]{};
    unsigned writable = 0;
    for (const auto& h : hooks) {
        if (!VirtualProtect(reinterpret_cast<void*>(h.address), h.length, PAGE_EXECUTE_READWRITE, &previous[writable])) break;
        ++writable;
    }
    const bool ready = writable == std::size(hooks);
    if (ready) {
        for (const auto& h : hooks) {
            auto* address = reinterpret_cast<Byte*>(h.address);
            WriteBranch(address, h.original ? 0xE9 : 0xE8, h.replacement);
            std::memset(address + 5, 0x90, h.length - 5);
            FlushInstructionCache(GetCurrentProcess(), address, h.length);
        }
    }
    while (writable) {
        const auto& h = hooks[--writable];
        VirtualProtect(reinterpret_cast<void*>(h.address), h.length, previous[writable], &prot);
    }
    if (!ready) VirtualFree(code, 0, MEM_RELEASE);
    return ready;
}

int Startup(const std::filesystem::path& loaderDirectory) {
    try {
        wchar_t path[MAX_PATH];
        const auto length = GetModuleFileNameW(nullptr, path, MAX_PATH);
        if (!length || length == MAX_PATH) return 1;
        root = std::filesystem::path(path).parent_path();
        modLoaderRoot = loaderDirectory;
        const auto mod = modLoaderRoot / L"Addon Clothing";
        std::filesystem::create_directories(mod);
        auto ini = mod / L"config.ini";
        if (!std::filesystem::exists(ini)) ini = root / L"AddonClothing/config.ini";
        if (!GetPrivateProfileIntW(L"AddonClothing", L"Enabled", 1, ini.c_str())) return 0;
        const auto base = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
        if (base != 0x400000) return 1;
        const auto& pe = at<IMAGE_NT_HEADERS32>(base + at<IMAGE_DOS_HEADER>(base).e_lfanew);
        if (pe.FileHeader.TimeDateStamp != 0x427101CA || pe.OptionalHeader.SizeOfImage != 0x1177000) {
            Log("unsupported gta_sa.exe");
            return 1;
        }
        HMODULE pinned{};
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                                reinterpret_cast<LPCWSTR>(&Startup), &pinned)) return 1;
        if (!InstallHooks()) return 1;
        ReadRegistry();
        try { LoadAutomaticPacks(); }
        catch (const std::exception& e) { Log(e.what()); }
        if (items.empty()) Log("no active packs; save inventory remains available");
        Log("native clothes hooks active");
        return 0;
    } catch (const std::exception&) {
        if (!root.empty()) Log("startup failed while reading packs");
    }
    return 1;
}
} // namespace
}

int StartAddonClothing(const std::filesystem::path& loaderDirectory) {
    static const int result = clothing::Startup(loaderDirectory);
    return result;
}
