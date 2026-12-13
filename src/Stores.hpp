#pragma once

#include <array>
#include <string_view>

namespace clothing {
struct Store {
    const char* folder;
    const char* code;
};

inline constexpr std::array Stores{
    Store{"Binco", "CSCHP"},
    Store{"ProLaps", "CSSPRT"},
    Store{"Sub Urban", "LACS1"},
    Store{"Zip", "CLOTHGP"},
    Store{"Victim", "CSDESGN"},
    Store{"Didier Sachs", "CSEXL"},
};

inline bool StoreListContains(std::string_view stores, std::string_view wanted) {
    const auto uppercase = [](char c) { return c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c; };
    while (!stores.empty()) {
        const auto separator = stores.find(',');
        const auto entry = stores.substr(0, separator);
        if (entry.size() == wanted.size()) {
            std::size_t i = 0;
            while (i < entry.size() && uppercase(entry[i]) == uppercase(wanted[i])) ++i;
            if (i == entry.size()) return true;
        }
        if (separator == std::string_view::npos) break;
        stores.remove_prefix(separator + 1);
    }
    return false;
}
}
