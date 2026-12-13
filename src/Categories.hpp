#pragma once

#include <array>

namespace clothing {
struct Category {
    const char* folder;
    const char* englishFolder;
    unsigned textureSlot, modelSlot;
    const char* fallbackTexture;
    const char* fallbackModel;
};

inline constexpr unsigned TextureSlots = 18;
inline constexpr unsigned ModelSlots = 10;

// Native Binco categories use texture indices. The saved model array uses different indices.
inline constexpr std::array Categories{
    Category{"Torso",    "Tops",     0, 0, "tshirtwhite",    "tshirt"},
    Category{"Calcas",   "Pants",    2, 3, "jeansdenim",     "jeans"},
    Category{"Sapatos",  "Shoes",    3, 4, "sneakerbincblk", "sneaker"},
    Category{"Correntes","Chains",  13, 5, nullptr,         nullptr},
    Category{"Relogios", "Watches", 14, 6, nullptr,          nullptr},
    Category{"Oculos",   "Glasses", 15, 7, nullptr,          nullptr},
    Category{"Chapeus",  "Hats",    16, 8, nullptr,          nullptr},
};

constexpr const Category* CategoryForSlot(unsigned slot) {
    for (const auto& category : Categories)
        if (category.textureSlot == slot) return &category;
    return nullptr;
}
}
