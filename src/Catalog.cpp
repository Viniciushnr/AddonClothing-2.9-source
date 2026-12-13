#include "Engine.hpp"
#include "Stores.hpp"

#include <algorithm>
#include <charconv>
#include <cstring>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace clothing {
std::vector<Item> items;
unsigned nativeItems{};

unsigned Key(const char* name) { return reinterpret_cast<unsigned(__cdecl*)(const char*)>(0x53CF30)(name); }

void ReadRegistry() {
    std::ifstream file(root / L"AddonClothing/registry.txt");
    std::unordered_set<std::string> ids, tags, textures;
    for (std::string line; std::getline(file, line);) {
        if (line.empty() || line[0] == '#') continue;
        Item item;
        std::istringstream in(line);
        if (!(in >> item.id >> item.texture >> item.model >> item.tag >> item.stores >> item.slot >> item.price >> item.respect >> item.appeal) ||
            item.id.size() > 64 || item.texture.size() > 19 || item.model.size() > 19 || item.tag.size() != 7 ||
            !CategoryForSlot(item.slot) || (item.slot != 0 && item.model == "tshirt") ||
            item.respect < 0 || item.respect > 25 || item.appeal < 0 || item.appeal > 25 || item.price > 999999 ||
            ids.contains(item.id) || tags.contains(item.tag) || textures.contains(item.texture)) {
            Log("registry row invalid or duplicate");
            continue;
        }
        const auto mount = modLoaderRoot / L"Addon Clothing - Assets/player.img";
        if (!std::filesystem::is_regular_file(mount / (item.texture + ".txd")) ||
            (item.model != "tshirt" && !std::filesystem::is_regular_file(mount / (item.model + ".dff")))) {
            Log("registry row skipped because an asset is missing");
            continue;
        }
        ids.insert(item.id);
        tags.insert(item.tag);
        textures.insert(item.texture);
        items.push_back(std::move(item));
    }
    std::ranges::sort(items, {}, &Item::id);
}

void RegisterItems() {
    if (!nativeItems || nativeItems > shopping.itemCapacity) return;
    std::unordered_set<unsigned> keys(shopping.keys, shopping.keys + nativeItems);
    keys.reserve(nativeItems + items.size());
    auto count = nativeItems;
    for (auto& item : items) {
        item.index = -1;
        item.priceIndex = -1;
        item.key = Key(item.texture.c_str());
        item.modelKey = Key(item.model.c_str());
        if (!item.key || !item.modelKey || count == shopping.itemCapacity || !keys.insert(item.key).second) {
            Log("catalog entry rejected: hash collision or native shopping limit");
            continue;
        }
        item.index = static_cast<int>(count);
        shopping.keys[count] = item.key;
        shopping.bought[count] = false;
        shopping.stats[count] = {1, static_cast<std::int8_t>(item.respect), 2, static_cast<std::int8_t>(item.appeal)};
        ++count;
    }
    at<unsigned>(0xA9A310) = count;
}

bool Bought(const Item& item) { return item.index >= 0 && shopping.bought[item.index]; }
bool Buyable(const Item& item) {
    if (item.index < 0 || item.priceIndex < 0 || at<unsigned>(0xA9A7C8) != 4) return false;
    const auto count = std::min(at<unsigned>(0xA9A7CC), shopping.priceCapacity);
    return static_cast<unsigned>(item.priceIndex) < count && shopping.prices[item.priceIndex].key == item.key;
}

bool BelongsTo(const Item& item, const char* store) {
    return StoreListContains(item.stores, {store, strnlen(store, 24)});
}

bool Mounted(const Item& item) {
    const auto sectors = [](const std::string& file) {
        unsigned pos{}, size{};
        const auto found = reinterpret_cast<bool(__thiscall*)(void*, unsigned, unsigned*, unsigned*)>(0x5324D0)(
            reinterpret_cast<void*>(0xBC12C0), Key(file.c_str()), &pos, &size);
        return found ? size : 0;
    };
    return CategoryForSlot(item.slot) && sectors(item.texture + ".txd") && sectors(item.model + ".dff");
}

void AppendPrices() {
    if (at<unsigned>(0xA9A7C8) != 4) return;
    auto& count = at<unsigned>(0xA9A7CC);
    const auto loaded = std::min(count, shopping.priceCapacity);
    std::unordered_map<unsigned, int> prices;
    prices.reserve(loaded);
    for (unsigned i = 0; i < loaded; ++i) prices.try_emplace(shopping.prices[i].key, static_cast<int>(i));
    for (auto& item : items) {
        if (item.index < 0) continue;
        if (const auto existing = prices.find(item.key); existing != prices.end()) {
            item.priceIndex = existing->second;
            continue;
        }
        if (count >= shopping.priceCapacity) break;
        item.priceIndex = static_cast<int>(count);
        auto& row = shopping.prices[count++];
        row = {item.key, item.price, item.modelKey, item.slot, {}};
        std::copy_n(item.tag.data(), item.tag.size(), row.tag);
    }
}

void __cdecl ReadStats() {
    origStats();
    nativeItems = at<unsigned>(0xA9A310);
    ResetDeferredPurchases();
    RegisterItems();
    Log("shopping registry initialized");
}

void __cdecl ReadPrices(const char* section) {
    reinterpret_cast<void(__cdecl*)(const char*)>(0x49B8D0)(section);
    AppendPrices();
}

void __cdecl ReadScriptPrices(const char* section) {
    ReadPrices(section);
    // The wardrobe builds its category list from purchased items in the selected shop.
    if (at<unsigned>(0xA9A7C8) != 4 || scm<int>(39248) != 5 || scm<int>(39472) != 1 || scm<int>(39480) != 0)
        return;
    const auto shop = scm<unsigned>(39488);
    if (shop >= Rows) return;
    const auto* store = &scm<char>(39684 + 8 * shop);
    if (_strnicmp(store, reinterpret_cast<const char*>(0xA9A7D8), 8)) return;

    auto& count = at<unsigned>(0xA9A7F0);
    if (count >= shopping.priceCapacity) return;
    const auto* prices = shopping.prices;
    const auto priceCount = std::min(at<unsigned>(0xA9A7CC), shopping.priceCapacity);
    const auto hasBought = reinterpret_cast<bool(__cdecl*)(unsigned)>(0x49B5E0);
    std::array<bool, TextureSlots> present{};
    for (unsigned index = 0; index < count; ++index) {
        const auto key = shopping.contents[index];
        const auto* price = std::find_if(prices, prices + priceCount, [key](const auto& row) { return row.key == key; });
        if (price != prices + priceCount && CategoryForSlot(price->slot) && hasBought(key))
            present[price->slot] = true;
    }
    for (const auto& item : items) {
        if (count >= shopping.priceCapacity) break;
        if (CategoryForSlot(item.slot) && !present[item.slot] && Bought(item) &&
            BelongsTo(item, store) && Buyable(item) && Mounted(item)) {
            shopping.contents[count++] = item.key;
            present[item.slot] = true;
        }
    }
}
}
