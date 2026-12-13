#include "Engine.hpp"
#include "Locale.hpp"

#include <algorithm>
#include <cstring>

namespace clothing {
namespace {
struct Menu {
    unsigned char colors[64], type;
    char labels[4][Rows][10];
    int numbers[4][Rows], numbers2[4][Rows];
    char headers[4][10], title[10];
    bool selectable[Rows];
    unsigned char owned[Rows], align[4], headerAlign[4], rowCount, colCount;
    bool interactive[4];
    float widths[4], position[2];
    bool background;
    std::int8_t selected, accepted;
};
static_assert(sizeof(Menu) == 0x418 && offsetof(Menu, selected) == 0x415);

struct RowsSnapshot {
    std::array<int, Rows> keys{}, models{}, prices{}, slots{}, states{};
    std::array<char, Rows * 8> labels{};
    int count{};
};

struct Context {
    bool wardrobe;
    unsigned labels, count, slot;
    std::array<char, 9> store{};
};

int page{};
unsigned firstKey{};
RowsSnapshot stockRows;
Menu stockMenu;
Context previous{};
bool nextHeld{}, prevHeld{};

bool FindContext(unsigned menuId, Menu& menu, Context& ctx) {
    if (menu.type || menu.colCount != 1 || (std::strncmp(menu.title, "CLOTCHO", 8) &&
        std::strncmp(menu.title, ClothingPageTag, sizeof(ClothingPageTag))))
        return false;
    const auto selectedSlot = scm<unsigned>(10052);
    if (scm<int>(39960) == 6 && scm<int>(9696) == 1 && scm<unsigned>(9692) == menuId && scm<int>(39992) == 0 &&
        CategoryForSlot(selectedSlot)) {
        ctx = {false, 9800, 40000, selectedSlot, {}};
        std::copy_n(reinterpret_cast<const char*>(0xA9A7D8), 8, ctx.store.data());
        return true;
    }
    if (scm<int>(39248) == 7 && scm<int>(39880) == 1 && scm<unsigned>(39876) == menuId && scm<int>(39472) == 0) {
        const auto shop = scm<unsigned>(39488);
        const auto category = scm<unsigned>(39868);
        if (shop >= Rows || category >= Rows) return false;
        const auto slot = scm<unsigned>(39812 + 4 * category);
        if (!CategoryForSlot(slot)) return false;
        ctx = {true, 39588, 39872, slot, {}};
        std::copy_n(&scm<char>(39684 + 8 * shop), 8, ctx.store.data());
        return true;
    }
    return false;
}

void TransferRows(RowsSnapshot& data, const Context& ctx, bool restore) {
    const auto transfer = [restore](auto& local, unsigned offset) {
        auto& native = scm<std::remove_reference_t<decltype(local)>>(offset);
        if (restore) native = local;
        else local = native;
    };
    transfer(data.keys, 9752);
    transfer(data.models, 9896);
    transfer(data.states, 9992);
    transfer(data.labels, ctx.labels);
    if (!ctx.wardrobe) {
        transfer(data.prices, 9704);
        transfer(data.slots, 9944);
    }
    transfer(data.count, ctx.count);
}

void ShowPage(Menu& menu, const Context& ctx, const std::vector<const Item*>& available) {
    const auto offset = static_cast<std::size_t>(page - 1) * Rows;
    const auto count = std::min<std::size_t>(available.size() - offset, Rows);
    RowsSnapshot data{};
    data.count = static_cast<int>(count);
    firstKey = available[offset]->key;
    std::memset(menu.title, 0, sizeof(menu.title));
    std::memcpy(menu.title, ClothingPageTag, sizeof(ClothingPageTag));
    for (unsigned row = 0; row < Rows; ++row) {
        auto& label = menu.labels[0][row];
        std::fill(std::begin(label), std::end(label), '\0');
        menu.selectable[row] = false;
        menu.owned[row] = 0;
        data.keys[row] = -1;
        if (row >= count) continue;
        const auto& item = *available[offset + row];
        const bool owned = Bought(item);
        const bool equipped = scm<unsigned>(10168) == item.key;
        data.keys[row] = static_cast<int>(item.key);
        data.models[row] = static_cast<int>(item.modelKey);
        data.slots[row] = static_cast<int>(item.slot);
        data.states[row] = equipped ? 0 : owned ? 1 : 2;
        data.prices[row] = reinterpret_cast<int(__cdecl*)(unsigned)>(0x49AD50)(item.key);
        std::copy_n(item.tag.data(), 7, label);
        std::copy_n(item.tag.data(), 7, data.labels.data() + row * 8);
        menu.selectable[row] = !equipped;
        menu.owned[row] = owned;
    }
    if (std::none_of(menu.selectable, menu.selectable + count, [](bool v) { return v; })) {
        // Keep a harmless row selected when the only piece is already worn.
        menu.selectable[0] = true;
    }
    menu.rowCount = static_cast<unsigned char>(count);
    menu.selected = 0;
    menu.accepted = -99;
    TransferRows(data, ctx, true);
}
} // namespace

void UpdatePage(unsigned char menuId) {
    if (items.empty() || menuId >= 2 || at<int>(0xC8D4C0) != 9) return;
    auto* menu = at<Menu*[2]>(0xBA82D8)[menuId];
    Context ctx{};
    if (!menu || !FindContext(menuId, *menu, ctx)) return;
    if (previous.wardrobe != ctx.wardrobe || previous.store != ctx.store || previous.slot != ctx.slot ||
        (page && scm<unsigned>(9752) != firstKey)) page = 0;
    previous = ctx;

    DWORD pid{};
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    if (pid != GetCurrentProcessId()) return;
    const bool next = (GetAsyncKeyState(VK_NEXT) & 0x8000) != 0;
    const bool prev = (GetAsyncKeyState(VK_PRIOR) & 0x8000) != 0;
    const bool advance = next && !nextHeld;
    const bool back = prev && !prevHeld;
    nextHeld = next;
    prevHeld = prev;
    if (!advance && !back) return;
    if (back && page == 1) {
        TransferRows(stockRows, ctx, true);
        *menu = stockMenu;
        page = 0;
        return;
    }
    if (back && !page) return;
    std::vector<const Item*> available;
    for (const auto& item : items) {
        if (item.slot == ctx.slot && Buyable(item) && BelongsTo(item, ctx.store.data()) &&
            (!ctx.wardrobe || Bought(item)) && Mounted(item)) {
            available.push_back(&item);
        }
    }
    const auto requested = page + (advance ? 1 : -1);
    if (requested < 1 || static_cast<std::size_t>(requested - 1) * Rows >= available.size()) return;
    if (!page) { stockMenu = *menu; TransferRows(stockRows, ctx, false); }
    page = requested;
    ShowPage(*menu, ctx, available);
    Log(ctx.wardrobe ? "extra wardrobe page shown" : "extra shop page shown");
}

void __cdecl MenuInput(unsigned char menuId) {
    UpdatePage(menuId);
    origInput(menuId);
}
}
