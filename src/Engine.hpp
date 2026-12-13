#pragma once

#include <windows.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "Categories.hpp"

namespace clothing {
inline constexpr unsigned ItemLimit = 560;
inline constexpr unsigned PriceLimit = 300;
inline constexpr unsigned OriginalPlayerDirectorySize = 550;
inline constexpr unsigned Rows = 12;
inline constexpr std::uintptr_t ScriptSpace = 0xA49960;

template<typename T> T& at(std::uintptr_t address) { return *reinterpret_cast<T*>(address); }
template<typename T> T& scm(unsigned offset) { return at<T>(ScriptSpace + offset); }

struct Price { unsigned key, price, model, slot; char tag[8]; };
static_assert(sizeof(Price) == 0x18);
using StatModifiers = std::array<std::int8_t, 4>;
struct ShoppingTables {
    unsigned* keys;
    bool* bought;
    StatModifiers* stats;
    Price* prices;
    unsigned* contents;
    unsigned itemCapacity, priceCapacity;
};
extern ShoppingTables shopping;
bool InstallExpandedTables(std::size_t directoryEntries, std::size_t addons);
struct Item {
    std::string id, texture, model, tag, stores;
    unsigned price{}, slot{}, key{}, modelKey{};
    int respect{}, appeal{}, index{-1}, priceIndex{-1};
};

extern std::filesystem::path root;
extern std::filesystem::path modLoaderRoot;
extern std::vector<Item> items;
extern unsigned nativeItems;
void Log(const char* message);
void ReadRegistry();
void LoadAutomaticPacks();
void RegisterItems();
bool Buyable(const Item& item);
bool Bought(const Item& item);
bool BelongsTo(const Item& item, const char* store);
bool Mounted(const Item& item);
void AppendPrices();
void ResetDeferredPurchases();
unsigned Key(const char* name);

void UpdatePage(unsigned char menuId);
void __cdecl ReadStats();
void __cdecl ReadPrices(const char* section);
void __cdecl ReadScriptPrices(const char* section);
void __cdecl MenuInput(unsigned char menuId);
bool __cdecl SaveGame();
bool __cdecl LoadGame(bool* loaded);
void __cdecl SaveShopping();
struct ClothesTexture;
void __cdecl OverlayClothing(ClothesTexture* destination, ClothesTexture* source);

using StatsFn = void(__cdecl*)();
using InputFn = void(__cdecl*)(unsigned char);
using SaveFn = bool(__cdecl*)();
using LoadFn = bool(__cdecl*)(bool*);
extern StatsFn origStats;
extern InputFn origInput;
extern SaveFn origSave;
extern LoadFn origLoad;
}
