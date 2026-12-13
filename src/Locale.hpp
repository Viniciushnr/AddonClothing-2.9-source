#pragma once

#ifdef ADDON_CLOTHING_EN
inline constexpr bool AddonEnglish = true;
inline constexpr char ClothingPageTag[] = "ACL9EN";
inline constexpr char UnnamedClothes[] = "Add-on clothing";
#else
inline constexpr bool AddonEnglish = false;
inline constexpr char ClothingPageTag[] = "ACL9PT";
inline constexpr char UnnamedClothes[] = "Roupa extra";
#endif
