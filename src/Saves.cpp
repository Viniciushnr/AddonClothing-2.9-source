#include "Engine.hpp"
#include "Inventory.hpp"
#include "SaveNative.hpp"

#include <set>

namespace clothing {
namespace {
struct Equipped {
    const Item* item{};
    unsigned model{}, texture{};
};
using Outfits = std::array<Equipped, Categories.size()>;

std::set<std::string> deferredPurchases;

void WriteInventory(const std::filesystem::path& save, const Outfits& outfit) {
    if (save.empty()) return;
    inventory::Outfit data;
    data.bought = deferredPurchases;
    for (const auto& item : items) if (Bought(item)) data.bought.insert(item.id);
    for (const auto& piece : outfit)
        if (piece.item && Bought(*piece.item)) data.equipped.push_back(piece.item->id);
    if (data.bought.empty() && !std::filesystem::exists(inventory::AdjacentPath(save))) return;
    Log(inventory::Write(save, data) ? "add-on inventory saved next to game slot" : "could not write add-on inventory");
}

void ReadInventory(const std::filesystem::path& save) {
    const auto data = inventory::Read(save, root);
    deferredPurchases = data.bought;
    if (data.bought.empty()) return;
    for (const auto& item : items) {
        if (item.index < 0 || !deferredPurchases.erase(item.id)) continue;
        savedgame::MarkPurchased(static_cast<unsigned>(item.index));
    }
    const auto [ped, clothes] = savedgame::CurrentPlayer();
    if (!clothes) return;
    std::array<const Item*, TextureSlots> equipped{};
    const auto restore = [&](const std::string& id, bool torsoOnly) {
        for (const auto& item : items) {
            if (item.id != id || (torsoOnly && item.slot != 0)) continue;
            if (Bought(item) && CategoryForSlot(item.slot))
                equipped[item.slot] = &item;
            break;
        }
    };
    if (!data.oldTorso.empty()) restore(data.oldTorso, true);
    for (const auto& id : data.equipped) restore(id, false);
    bool rebuild = false;
    for (const auto& category : Categories) {
        const auto* item = equipped[category.textureSlot];
        if (!item || !Bought(*item) || !Mounted(*item)) continue;
        clothes->textures[category.textureSlot] = item->key;
        clothes->models[category.modelSlot] = item->modelKey;
        rebuild = true;
    }
    if (rebuild) savedgame::Rebuild(ped);
    Log("add-on inventory loaded");
}
} // namespace

void ResetDeferredPurchases() { deferredPurchases.clear(); }

void __cdecl SaveShopping() {
    auto& count = savedgame::CatalogueSize();
    const auto runtimeCount = count;
    if (nativeItems && nativeItems <= runtimeCount) count = nativeItems;
    savedgame::StoreNativeCatalogue();
    count = runtimeCount;
}

bool __cdecl SaveGame() {
    // Native OpenFileForWriting uses ms_SaveFileName. Resolve relative paths before
    // anyone in the save chain changes the working directory.
    std::filesystem::path save;
    try { save = savedgame::CurrentFile(false); }
    catch (const std::exception&) { Log("could not resolve game save path"); }
    auto* clothes = savedgame::CurrentPlayer().clothes;
    Outfits outfit{};
    if (clothes) {
        for (std::size_t i = 0; i < Categories.size(); ++i) {
            const auto& category = Categories[i];
            auto& texture = clothes->textures[category.textureSlot];
            auto& model = clothes->models[category.modelSlot];
            for (const auto& item : items) {
                if (!item.key || item.slot != category.textureSlot || texture != item.key) continue;
                outfit[i] = {&item, model, texture};
                texture = category.fallbackTexture ? Key(category.fallbackTexture) : 0;
                model = category.fallbackModel ? Key(category.fallbackModel) : 0;
                break;
            }
        }
    }
    const bool saved = origSave();
    if (clothes) {
        for (std::size_t i = 0; i < Categories.size(); ++i) {
            const auto& piece = outfit[i];
            if (!piece.item) continue;
            clothes->textures[Categories[i].textureSlot] = piece.texture;
            clothes->models[Categories[i].modelSlot] = piece.model;
        }
    }
    if (saved && !save.empty()) {
        try { WriteInventory(save, outfit); }
        catch (const std::exception&) { Log("sidecar save failed"); }
    }
    return saved;
}

bool __cdecl LoadGame(bool* loaded) {
    // GenericLoad opens ms_LoadFileName directly. The other filename buffer may
    // refer to a previous menu slot when a mod loads a session snapshot.
    std::filesystem::path save;
    try { save = savedgame::CurrentFile(true); }
    catch (const std::exception&) { Log("could not resolve game load path"); }
    const auto result = origLoad(loaded);
    if (result) {
        RegisterItems();
        ResetDeferredPurchases();
        try { ReadInventory(save); }
        catch (const std::exception&) { Log("sidecar load failed"); }
    }
    return result;
}
}
