#include "Engine.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <span>

namespace clothing {
namespace {
constexpr unsigned NativeKeys = 0xA97D90, NativeBought = 0xA972A0, NativeStats = 0xA974D0;
constexpr unsigned NativePrices = 0xA986F0, NativeContents = 0xA9A318;

struct DirectoryEntry {
    unsigned sector;
    std::uint16_t sectors, archivedSectors;
    char name[24];
};
static_assert(sizeof(DirectoryEntry) == 32 && sizeof(bool) == 1 && sizeof(void*) == 4);

struct TableStorage {
    std::unique_ptr<DirectoryEntry[]> directory;
    std::unique_ptr<unsigned[]> keys, contents;
    std::unique_ptr<bool[]> bought;
    std::unique_ptr<StatModifiers[]> stats;
    std::unique_ptr<Price[]> prices;
};

struct Operand {
    std::uintptr_t address;
    unsigned expected, replacement;
    DWORD protection{};
};

TableStorage storage;

bool PatchOperands(std::span<Operand> patches) {
    for (const auto& patch : patches) {
        unsigned original;
        std::memcpy(&original, reinterpret_cast<const void*>(patch.address), sizeof(original));
        if (original == patch.expected) continue;
        char message[100];
        std::snprintf(message, sizeof(message), "expanded clothing tables conflict at %08lx",
                      static_cast<unsigned long>(patch.address));
        Log(message);
        return false;
    }

    std::size_t writable{};
    for (auto& patch : patches) {
        if (!VirtualProtect(reinterpret_cast<void*>(patch.address), sizeof(unsigned), PAGE_EXECUTE_READWRITE,
                            &patch.protection)) break;
        ++writable;
    }
    const bool ready = writable == patches.size();
    if (ready) {
        for (const auto& patch : patches) {
            auto* code = reinterpret_cast<void*>(patch.address);
            std::memcpy(code, &patch.replacement, sizeof(patch.replacement));
            FlushInstructionCache(GetCurrentProcess(), code, sizeof(patch.replacement));
        }
    }
    while (writable) {
        const auto& patch = patches[--writable];
        DWORD ignored;
        VirtualProtect(reinterpret_cast<void*>(patch.address), sizeof(unsigned), patch.protection, &ignored);
    }
    return ready;
}
}

ShoppingTables shopping{
    reinterpret_cast<unsigned*>(NativeKeys), reinterpret_cast<bool*>(NativeBought),
    reinterpret_cast<StatModifiers*>(NativeStats), reinterpret_cast<Price*>(NativePrices),
    reinterpret_cast<unsigned*>(NativeContents), ItemLimit, PriceLimit
};

bool InstallExpandedTables(std::size_t directoryEntries, std::size_t addons) {
    const auto directoryCapacity = std::max<std::size_t>(directoryEntries, OriginalPlayerDirectorySize);
    if (!addons && directoryCapacity == OriginalPlayerDirectorySize) return true;
    constexpr auto maxBytes = static_cast<std::size_t>(std::numeric_limits<int>::max());
    if (directoryCapacity > maxBytes / sizeof(DirectoryEntry) || addons > maxBytes / sizeof(Price) - ItemLimit)
        return false;

    TableStorage expanded;
    std::vector<Operand> patches;
    if (directoryCapacity > OriginalPlayerDirectorySize) {
        expanded.directory = std::make_unique<DirectoryEntry[]>(directoryCapacity);
        const auto address = reinterpret_cast<unsigned>(expanded.directory.get());
        const auto count = static_cast<unsigned>(directoryCapacity);
        // The directory is initialized both directly and inside CreateSkinnedClump.
        patches.insert(patches.end(), {
            {0x5A4191, 0xBBCDC8, address}, {0x5A4196, OriginalPlayerDirectorySize, count},
            {0x5A69E4, 0xBBCDC8, address}, {0x5A69E9, OriginalPlayerDirectorySize, count},
        });
    }

    auto tables = shopping;
    if (addons) {
        // The native reset routines clear purchase flags four bytes at a time.
        const auto items = static_cast<unsigned>((ItemLimit + addons + 3) & ~std::size_t{3});
        const auto prices = static_cast<unsigned>(PriceLimit + addons);
        expanded.keys = std::make_unique<unsigned[]>(items);
        expanded.bought = std::make_unique<bool[]>(items + 4);
        expanded.stats = std::make_unique<StatModifiers[]>(items + 1);
        expanded.prices = std::make_unique<Price[]>(prices + 1);
        expanded.contents = std::make_unique<unsigned[]>(prices);
        // Some native lookups index -1 for an unknown item. Keep a zeroed entry before those tables.
        tables = {expanded.keys.get(), expanded.bought.get() + 4, expanded.stats.get() + 1,
                  expanded.prices.get() + 1, expanded.contents.get(), items, prices};
        std::copy_n(shopping.keys, ItemLimit, tables.keys);
        std::copy_n(shopping.bought, ItemLimit, tables.bought);
        std::copy_n(shopping.stats, ItemLimit, tables.stats);
        std::copy_n(shopping.prices, PriceLimit, tables.prices);
        std::copy_n(shopping.contents, PriceLimit, tables.contents);

        // Absolute operands from the supported 1.0 US executable, including its relocated routines.
        const auto target = [&](unsigned original, const void* replacement, std::initializer_list<unsigned> sites) {
            for (const auto site : sites) patches.push_back({site, original, reinterpret_cast<unsigned>(replacement)});
        };
        target(NativeKeys, tables.keys, {0x49B7B5, 0x49BC57, 0x49BFB8, 0x49C299, 0x156B779, 0x156E339, 0x156F3D9});
        target(NativeBought, tables.bought, {0x49B7BB, 0x49BC6A, 0x49C067, 0x49C2A5, 0x5D3E2D, 0x5D3E8D,
                                            0x1562508, 0x156B78C, 0x156F3EC});
        const auto* stats = tables.stats[0].data();
        target(NativeStats,    stats,     {0x49B84B, 0x49C023, 0x156B709, 0x156B73C});
        target(NativeStats+1,  stats + 1, {0x49B880, 0x49C015, 0x156B701, 0x156B734});
        target(NativeStats+2,  stats + 2, {0x49B858, 0x49C03A, 0x156B720, 0x156B755});
        target(NativeStats+3,  stats + 3, {0x49B88A, 0x49C032, 0x156B718, 0x156B74D});
        target(NativePrices, tables.prices, {0x49AD32, 0x49AD62, 0x49B9C6, 0x49BB42, 0x49BC44, 0x49BE23,
                                            0x49BF84, 0x49BFB1, 0x156F092, 0x156F0E2});
        target(NativePrices+4, &tables.prices->price, {0x49AD81, 0x49BB2B, 0x49BB58, 0x49BE41});
        target(NativePrices+8, &tables.prices->model, {0x49BA23, 0x49BA5B, 0x49BA99, 0x49BAB8, 0x49C0E8, 0x49C167,
                                                       0x49C1A2, 0x49C23E, 0x156F0C4});
        target(NativePrices+12, &tables.prices->slot, {0x49BAD1, 0x49C0B9, 0x49C0E2, 0x49C103, 0x49C138, 0x49C161, 0x156F0B9});
        target(NativePrices+16, tables.prices->tag, {0x49B9DD, 0x156F0FB});
        target(NativeContents, tables.contents, {0x46A5C7, 0x46EBA9, 0x49BC75, 0x49BDA1});
        for (const unsigned site : {0x49BC5F, 0x49BFC1, 0x49C294, 0x156B781, 0x156E341, 0x156F3E1})
            patches.push_back({site, ItemLimit, items});
        patches.push_back({0x49C2A0, ItemLimit / 4, items / 4});
        patches.push_back({0x1562501, ItemLimit / 4, items / 4});
    }

    if (!PatchOperands(patches)) return false;
    storage = std::move(expanded);
    shopping = tables;
    char message[140];
    std::snprintf(message, sizeof(message), "clothing capacity: %zu directory entries, %u shopping items, %u price rows",
                  directoryCapacity, shopping.itemCapacity, shopping.priceCapacity);
    Log(message);
    return true;
}
}
