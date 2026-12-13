#include "SaveNative.hpp"
#include "Engine.hpp"
#include "Inventory.hpp"

namespace clothing::savedgame {
Player CurrentPlayer() {
    auto* ped = reinterpret_cast<void*(__cdecl*)(int)>(0x56E210)(0);
    if (!ped) return {};
    const auto data = at<std::uintptr_t>(reinterpret_cast<std::uintptr_t>(ped) + 0x480);
    return {ped, data ? at<Clothes*>(data + 4) : nullptr};
}

std::filesystem::path CurrentFile(bool loading) {
    // These are the buffers opened directly by the retail save/load functions.
    // The secondary menu path may be stale after a co-op snapshot.
    const auto* name = reinterpret_cast<const char*>(loading ? 0xC15FC8 : 0xC16DB8);
    const auto limit = loading ? 104u : 256u;
    const auto length = strnlen(name, limit);
    if (!length || length == limit) return {};
    wchar_t wide[MAX_PATH];
    const auto chars = MultiByteToWideChar(CP_ACP, 0, name, static_cast<int>(length), wide, MAX_PATH - 1);
    if (!chars) return {};
    wide[chars] = 0;
    wchar_t absolute[MAX_PATH];
    const auto total = GetFullPathNameW(wide, MAX_PATH, absolute, nullptr);
    if (!total || total >= MAX_PATH) return {};
    const std::filesystem::path path(absolute);
    return inventory::IsGameSlot(path) ? path : std::filesystem::path{};
}

void Rebuild(void* ped) { reinterpret_cast<void(__cdecl*)(void*, bool)>(0x5A82C0)(ped, false); }
void MarkPurchased(unsigned index) { shopping.bought[index] = true; }
unsigned& CatalogueSize() { return at<unsigned>(0xA9A310); }
void StoreNativeCatalogue() { reinterpret_cast<void(__cdecl*)()>(0x5D3DE0)(); }
}
