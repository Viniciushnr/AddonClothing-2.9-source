#pragma once

#include "Categories.hpp"

#include <filesystem>

namespace clothing::savedgame {
struct Clothes { unsigned models[ModelSlots], textures[TextureSlots]; float fat, muscle; };
static_assert(sizeof(Clothes) == 0x78);

struct Player { void* ped; Clothes* clothes; };

Player CurrentPlayer();
std::filesystem::path CurrentFile(bool loading);
void Rebuild(void* ped);
void MarkPurchased(unsigned index);
unsigned& CatalogueSize();
void StoreNativeCatalogue();
}
