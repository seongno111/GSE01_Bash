#pragma once

#include "GameRules.h"
#include <algorithm>
#include <cmath>

namespace LevelScaling
{
    inline constexpr float HealthPerLevel = .12f;
    inline constexpr float DamagePerLevel = .08f;
    inline constexpr float ArmorPerLevel = .025f;
    inline constexpr float ExperiencePerLevel = .05f;

    constexpr int WorldLevel(int playerLevel)
    {
        const int growth = std::clamp(playerLevel, 1, GameRules::MaximumLevel) - 1;
        return 1 + growth * 3 / 5;
    }

    struct Factors
    {
        int level;
        float health;
        float damage;
        float armor;
        float experience;
    };

    inline Factors ForLevel(int level)
    {
        level = std::clamp(level, 1, GameRules::MaximumLevel);
        const float growth = static_cast<float>(level - 1);
        return {level,
                1 + HealthPerLevel * growth,
                1 + DamagePerLevel * growth,
                1 + ArmorPerLevel * growth,
                1 + ExperiencePerLevel * growth};
    }

    inline void RescaleHealth(float& health, float& maximum, float ratio)
    {
        const float fraction = maximum > 0 ? std::clamp(health / maximum, 0.0f, 1.0f) : 0;
        maximum *= ratio;
        health = maximum * fraction;
    }
} // namespace LevelScaling
