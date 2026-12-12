#include "stdafx.h"
#include "Prototype.h"
#include "GameRules.h"
#include "HeroWeapons.h"
#include "LevelScaling.h"
#include "NpcWorld.h"

#include <algorithm>
#include <cmath>
#include <iostream>

using namespace GameRules;

namespace
{
    constexpr int WeaponUpgradeInterval = 5;

    float WeaponLevelsGained(int level)
    {
        const int milestone =
            std::clamp(level, 1, MaximumLevel) / WeaponUpgradeInterval * WeaponUpgradeInterval;
        return float((std::max)(0, milestone - 1));
    }
} // namespace

float HeroWeapon::Damage(int level, int rank, int corruption) const
{
    const float growth = WeaponLevelsGained(level);
    return damage * (1 + .05f * growth) + 5.0f * growth + 4.0f * rank + .3f * corruption;
}

float HeroWeapon::Cooldown(int level) const
{
    return (std::max)(cooldown * .25f, cooldown * std::pow(.94f, WeaponLevelsGained(level)));
}

float HeroWeapon::SkillDamage(int level, int rank, int corruption) const
{
    return Damage(level, rank, corruption) * skill.damageScale
           * (1 + .015f * WeaponLevelsGained(level));
}

float HeroWeapon::SkillCooldown(int level) const
{
    return skill.cooldown * (1 - .006f * WeaponLevelsGained(level));
}

float HeroWeapon::VfxIntensity(int level, bool skill)
{
    const float progress = WeaponLevelsGained(level) / (MaximumLevel - 1);
    return 1 + (skill ? .75f : .45f) * std::sqrt(progress);
}

void Prototype::CollectLoot(LootActor& loot)
{
    ++m_CollectedItems;
    switch (loot.type)
    {
    case LootType::Upgrade:
        m_Player.shards += loot.amount;
        AddCombatText(m_Player.WorldX(),
                      m_Player.WorldY(),
                      "강화 파편 +" + std::to_string(loot.amount),
                      DamageColor);
        break;
    case LootType::Healing:
        m_Player.health = (std::min)(MaxHealth(), m_Player.health + MaxHealth() * 0.35f);
        AddCombatText(m_Player.WorldX(),
                      m_Player.WorldY(),
                      "생명력 회복",
                      Color(0.95f, 0.40f, 0.38f));
        break;
    case LootType::Essence:
        AddExperience(loot.amount);
        AddCombatText(m_Player.WorldX(),
                      m_Player.WorldY(),
                      "불의 정수 +" + std::to_string(loot.amount) + " 경험치",
                      DamageColor);
        break;
    case LootType::Purification:
        m_Player.purificationStones += loot.amount;
        AddCombatText(m_Player.WorldX(),
                      m_Player.WorldY(),
                      "정화석 +1 [T]",
                      Color(0.48f, 0.81f, 1));
        break;
    case LootType::Magnet:
        m_Player.magnetTime = 15;
        AddCombatText(m_Player.WorldX(), m_Player.WorldY(), "자석 효과 15초", ExperienceColor);
        break;
    }
}

float Prototype::MaxHealth() const
{
    return 100.0f + 15.0f * (m_Player.level - 1);
}

float Prototype::ProjectileDamage() const
{
    return HeroWeapons[m_Player.weapon].Damage(m_Player.level,
                                               m_Player.weaponRank,
                                               m_Player.corruption);
}

float Prototype::ProjectileCooldown() const
{
    return WeaponCooldown(m_Player.weapon);
}

float Prototype::WeaponCooldown(int weapon) const
{
    float cooldown = HeroWeapons[weapon].Cooldown(m_Player.level);
    if (m_Player.corruption < MutationThreshold
        || m_ModelAssets.CorruptedHero(HeroWeapons[weapon].key))
    {
        if (const auto* visual = m_ModelAssets.HeroWeaponActions(HeroWeapons[weapon].key))
        {
            // Keep the complete anticipation/contact/recovery instead of skipping poses.
            for (const auto& action : visual->attacks)
            {
                cooldown = (std::max)(cooldown, action.duration / 3.0f);
            }
        }
    }
    return cooldown;
}

int Prototype::ExperienceRequired() const
{
    return 40 + 25 * (m_Player.level - 1);
}

void Prototype::AddCombatText(double x, double y, const std::string& text, Color color)
{
    m_CombatText.Spawn(*this, x, y, text, color);
}

void Prototype::AddExperience(int amount)
{
    if (m_Player.level >= MaximumLevel)
    {
        return;
    }

    const int previousLevel = m_Player.level;
    m_Player.experience += amount;
    while (m_Player.level < MaximumLevel && m_Player.experience >= ExperienceRequired())
    {
        m_Player.experience -= ExperienceRequired();
        ++m_Player.level;
        m_Player.health = (std::min)(MaxHealth(), m_Player.health + 15.0f + MaxHealth() * 0.20f);
        m_Player.shotCooldown = (std::min)(m_Player.shotCooldown, ProjectileCooldown());
        AddCombatText(m_Player.WorldX(), m_Player.WorldY(), "레벨 상승!", ExperienceColor);
    }
    if (m_Player.level > previousLevel)
    {
        const bool upgraded =
            WeaponLevelsGained(m_Player.level) > WeaponLevelsGained(previousLevel);
        Notice("레벨 " + std::to_string(m_Player.level)
               + (upgraded ? " 달성! 평타·스킬·전투 이펙트 강화." : " 달성! 최대 체력 상승."));
    }

    if (m_Player.level == MaximumLevel)
    {
        m_Player.experience = 0;
    }
    SyncWorldLevel();
}

void Prototype::SyncWorldLevel()
{
    const auto scale = LevelScaling::ForLevel(m_Player.level);
    if (m_WorldScalingLevel == scale.level)
    {
        return;
    }
    size_t monsters = 0;
    size_t npcs = 0;
    for (auto& enemy : m_Enemies)
    {
        enemy.ApplyLevelScaling(scale.level);
        ++monsters;
    }
    if (m_NpcWorld)
    {
        for (ActorId id : m_NpcWorld->Actors())
        {
            if (auto* npc = dynamic_cast<NpcActor*>(m_Scene.Find(id)))
            {
                npc->ApplyLevelScaling(scale.level);
                ++npcs;
            }
        }
    }
    m_WorldScalingLevel = scale.level;
    std::cout << "[LevelScaling] level=" << scale.level << " hpMultiplier=" << scale.health
              << " damageMultiplier=" << scale.damage << " armorMultiplier=" << scale.armor
              << " xpMultiplier=" << scale.experience << " npcs=" << npcs
              << " monsters=" << monsters << " preserveHealthRatio=1\n";
}
