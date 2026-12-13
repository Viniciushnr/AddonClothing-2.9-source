#include "Engine.hpp"

#include <cstddef>
#include <cstring>

namespace clothing {
namespace {
struct Raster {
    void* parent;
    void* pixels;
    void* palette;
    int width, height, depth, stride;
};

static_assert(offsetof(Raster, width) == 0x0C && offsetof(Raster, stride) == 0x18);

bool Has32BitRows(const Raster& raster) {
    return raster.depth == 32 && raster.width > 0 && raster.height > 0 &&
        raster.stride > 0 && raster.width <= raster.stride / 4;
}
}

struct ClothesTexture { Raster* raster; };

void __cdecl OverlayClothing(ClothesTexture* destination, ClothesTexture* source) {
    if (!destination || !source) return;
    auto* dst = destination->raster;
    auto* src = source->raster;
    if (!dst || !src || dst == src) return;
    if (dst->width == src->width && dst->height == src->height) {
        reinterpret_cast<void(__cdecl*)(ClothesTexture*, ClothesTexture*)>(0x5A57B0)(destination, source);
        return;
    }

    const auto lock = reinterpret_cast<std::uint8_t*(__cdecl*)(Raster*, std::uint8_t, int)>(0x7FB2D0);
    const auto unlock = reinterpret_cast<Raster*(__cdecl*)(Raster*)>(0x7FAEC0);
    const auto* sourcePixels = lock(src, 0, 2); // rwRASTERLOCKREAD
    if (!sourcePixels) return;
    auto* destinationPixels = lock(dst, 0, 3); // rwRASTERLOCKREADWRITE
    if (destinationPixels && Has32BitRows(*src) && Has32BitRows(*dst)) {
        // Sample the incoming raster over the game's composite without changing either raster's size.
        for (unsigned y = 0; y < static_cast<unsigned>(dst->height); ++y) {
            const auto sourceY = y * static_cast<unsigned>(src->height) / static_cast<unsigned>(dst->height);
            const auto* from = sourcePixels + sourceY * src->stride;
            auto* to = destinationPixels + y * dst->stride;
            unsigned sourceX = 0;
            for (unsigned x = 0; x < static_cast<unsigned>(dst->width); ++x) {
                const auto* pixel = from + (sourceX / static_cast<unsigned>(dst->width)) * 4;
                if (pixel[3]) std::memcpy(to, pixel, 4);
                to += 4;
                sourceX += static_cast<unsigned>(src->width);
            }
        }
    }
    if (destinationPixels) unlock(dst);
    unlock(src);
}
}
