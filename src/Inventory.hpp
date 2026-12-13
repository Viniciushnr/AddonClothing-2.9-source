#pragma once

#include <filesystem>
#include <set>
#include <string>
#include <vector>

namespace clothing::inventory {
namespace fs = std::filesystem;

struct Outfit {
    std::set<std::string> bought;
    std::vector<std::string> equipped;
    std::string oldTorso;
};

bool IsGameSlot(const fs::path& save);
fs::path AdjacentPath(const fs::path& save);
fs::path PreviousPath(const fs::path& save, const fs::path& gameRoot);
Outfit Read(const fs::path& save, const fs::path& gameRoot);
bool Write(const fs::path& save, const Outfit& outfit);
}
