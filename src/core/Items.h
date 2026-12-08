#pragma once
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <optional>
#include <span>

namespace items {
    enum class Category : int { Blocks, FishingRod, Projectiles, Swords, Axes, EmptyHand };

    struct CategoryInfo {
        Category    category;
        const char* label;
        const char* description;
    };

    inline constexpr CategoryInfo kLeftCategories[] = {
        {Category::Swords, "Swords", "All swords"},
        {Category::Axes, "Axes", "All axes"},
        {Category::EmptyHand, "Hand", "Empty hand"},
    };

    inline constexpr CategoryInfo kRightCategories[] = {
        {Category::Blocks, "Blocks", "All placeable blocks"},
        {Category::FishingRod, "Rod", "Fishing rod"},
        {Category::Projectiles, "Projectiles", "Snowballs and eggs"},
    };

    inline constexpr int     kRodIndex = 1;
    inline constexpr uint8_t kRodBit   = 1u << kRodIndex;
    static_assert(kRightCategories[kRodIndex].category == Category::FishingRod);

    inline constexpr int kEmptyHandId    = 0;
    inline constexpr int kLastBlockId    = 255;
    inline constexpr int kFishingRodId   = 346;
    inline constexpr int kSnowballId     = 332;
    inline constexpr int kEggId          = 344;
    inline constexpr int kBucketId       = 325;
    inline constexpr int kWaterBucketId  = 326;
    inline constexpr int kLavaBucketId   = 327;
    inline constexpr int kIronAxeId      = 258;
    inline constexpr int kIronSwordId    = 267;
    inline constexpr int kWoodenSwordId  = 268;
    inline constexpr int kWoodenAxeId    = 271;
    inline constexpr int kStoneSwordId   = 272;
    inline constexpr int kStoneAxeId     = 275;
    inline constexpr int kDiamondSwordId = 276;
    inline constexpr int kDiamondAxeId   = 279;
    inline constexpr int kGoldenSwordId  = 283;
    inline constexpr int kGoldenAxeId    = 286;

    inline std::optional<Category> Categorize(int itemId) {
        if (itemId > kEmptyHandId && itemId <= kLastBlockId) return Category::Blocks;
        switch (itemId) {
        case kEmptyHandId:    return Category::EmptyHand;
        case kFishingRodId:   return Category::FishingRod;
        case kSnowballId:
        case kEggId:          return Category::Projectiles;
        case kWoodenSwordId:
        case kStoneSwordId:
        case kIronSwordId:
        case kGoldenSwordId:
        case kDiamondSwordId: return Category::Swords;
        case kWoodenAxeId:
        case kStoneAxeId:
        case kIronAxeId:
        case kGoldenAxeId:
        case kDiamondAxeId:   return Category::Axes;
        default:              return std::nullopt;
        }
    }

    inline constexpr int kBowId        = 261;
    inline constexpr int kMilkBucketId = 335;
    inline constexpr int kEnderPearlId = 368;
    inline constexpr int kPotionId     = 373;
    inline constexpr int kEnderEyeId   = 381;

    inline constexpr int kSingleUseItemIds[] = {
        kBowId, kBucketId, kWaterBucketId, kLavaBucketId, kMilkBucketId, kEnderPearlId, kPotionId, kEnderEyeId,
    };

    inline constexpr int kFoodItemIds[] = {
        260, 282, 297, 319, 320, 322, 349, 350, 357, 360, 363, 364, 365, 366,
        367, 375, 391, 392, 393, 394, 396, 400, 411, 412, 413, 423, 424,
    };

    inline bool IsSingleUse(int itemId) {
        const auto matches = [itemId](int id) { return id == itemId; };
        return std::ranges::any_of(kSingleUseItemIds, matches) || std::ranges::any_of(kFoodItemIds, matches);
    }

    inline bool IsFishingRod(int itemId) { return itemId == kFishingRodId; }

    constexpr int MaskLimit(std::span<const CategoryInfo> categories) {
        return (1 << static_cast<int>(categories.size())) - 1;
    }

    inline bool Allows(std::span<const CategoryInfo> categories, uint8_t mask, int itemId) {
        const auto category = Categorize(itemId);
        if (!category) return false;
        for (size_t i = 0; i < categories.size(); ++i)
            if (categories[i].category == *category) return ((mask >> i) & 1) != 0;
        return false;
    }
}
