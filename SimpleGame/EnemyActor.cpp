#include "stdafx.h"
#include "Prototype.h"
#include "GameRules.h"
#include "NpcWorld.h"
#include "LevelScaling.h"
#include "Outposts.h"
#include "WorldTerrain.h"

#include <algorithm>
#include <cmath>

using namespace GameRules;

EnemyActor::EnemyActor(Prototype& game, int tier)
    : EnemyActor(game,
                 tier == 2   ? MonsterKind::FieldWarden
                 : tier == 1 ? MonsterKind::TaintedRaider
                             : MonsterKind::WitheredHollow)
{
}

EnemyActor::EnemyActor(Prototype& game, MonsterKind species)
    : GameActor(game, MonsterStats(species).name, TickGroup::Enemy, ActorLayer::World),
      kind(species)
{
    const auto& stats = Definition();
    tier = kind == MonsterKind::FieldWarden ? 2 : kind == MonsterKind::TaintedRaider ? 1 : 0;
    maxHealth = stats.health;
    health = maxHealth;
    damage = stats.damage;
    speed = stats.moveSpeed;
    experience = stats.experience;
    specialCooldown = stats.specialCooldown * .5f;
}

void EnemyActor::ApplyLevelScaling(int playerLevel)
{
    int regionalBonus = kind == MonsterKind::TaintedRaider ? 1 : 0;
    if (outpost >= 0)
    {
        regionalBonus = Outposts[size_t(outpost)].levelBonus;
    }
    else if (UsesMonsterTactics())
    {
        constexpr std::array<int, size_t(Terrain::Biome::Count)> BiomeBonus{0, 2, 3, 4, 5, 6};
        const auto rx = Terrain::FloorDiv(ChunkOf(homeX), Terrain::ChunksPerRegion);
        const auto ry = Terrain::FloorDiv(ChunkOf(homeY), Terrain::ChunksPerRegion);
        regionalBonus = BiomeBonus[size_t(Terrain::RegionBiome(rx, ry, m_Game.m_WorldSeed))];
    }
    const int bossBonus = Definition().boss ? 2 : 0;
    const auto next =
        LevelScaling::ForLevel(LevelScaling::WorldLevel(playerLevel) + regionalBonus + bossBonus);
    if (scalingLevel == next.level)
    {
        return;
    }
    const auto previous = LevelScaling::ForLevel(scalingLevel);
    LevelScaling::RescaleHealth(health, maxHealth, next.health / previous.health);
    damage *= next.damage / previous.damage;
    experience = static_cast<int>(std::lround(Definition().experience * next.experience));
    scalingLevel = next.level;
}

float EnemyActor::Armor() const
{
    return Definition().armor * LevelScaling::ForLevel(scalingLevel).armor;
}

void EnemyActor::PromoteOutpostBoss(MonsterKind species)
{
    kind = species;
    const auto& stats = Definition();
    tier = 0;
    scalingLevel = 1;
    health = maxHealth = stats.health;
    damage = stats.damage;
    speed = stats.moveSpeed;
    experience = stats.experience;
    ApplyLevelScaling(m_Game.Player().level);
    ResetAnimation();
    ResetCombat();
    alive = true;
    respawn = 0;
    raidVillage = -1;
    SetEnabled(true);
}

float EnemyActor::DamageMultiplier() const
{
    return LevelScaling::ForLevel(scalingLevel).damage;
}

float EnemyActor::SpecialPower() const
{
    const auto scale = LevelScaling::ForLevel(scalingLevel);
    return Definition().specialDamage
           * (Definition().ability == MonsterAbility::Mend ? scale.health : scale.damage);
}

void EnemyActor::Update(float dt)
{
    if (outpost >= 0 || IsStunned())
    {
        return;
    }
    auto& enemy = *this;
    Actor* target = &m_Game.m_Player;
    if (m_Game.m_NpcWorld)
    {
        if (!CommittingAttack())
        {
            if (m_Game.Time() >= nextTargetScan)
            {
                nextTargetScan = m_Game.Time() + .4f;
                target = m_Game.m_NpcWorld->EnemyTarget(*this);
                combatTarget = target ? target->Id() : InvalidActor;
            }
            else
            {
                target = m_Game.Scene().Find(combatTarget);
            }
        }
        else
        {
            target = m_Game.Scene().Find(combatTarget);
        }
    }
    const auto* npc = dynamic_cast<const NpcActor*>(target);
    const bool sanctuary = !target || !target->EnabledInHierarchy() || (npc && !npc->vitals.alive)
                           || InsideSanctuary(target->WorldX(), target->WorldY());
    const double targetX = target ? target->WorldX() : homeX;
    const double targetY = target ? target->WorldY() : homeY;

    if (!enemy.alive)
    {
        enemy.respawn = (std::max)(0.0f, enemy.respawn - dt);
        if (enemy.respawn <= 0
            && Length(m_Game.m_Player.WorldX() - enemy.homeX,
                      m_Game.m_Player.WorldY() - enemy.homeY)
                   > 3.5)
        {
            enemy.SetWorldPosition(enemy.homeX, enemy.homeY);
            enemy.ResetAnimation();
            enemy.ResetCombat();
            enemy.health = enemy.maxHealth;
            enemy.alive = true;
        }
        return;
    }

    double dx = targetX - enemy.WorldX();
    double dy = targetY - enemy.WorldY();
    const double distance = Length(dx, dy);
    const double homeDistance = Length(WorldX() - homeX, WorldY() - homeY);
    const double leash = UsesMonsterTactics() ? Definition().leashRange : 7;
    if (!returningHome && homeDistance > leash)
    {
        returningHome = true;
        m_Game.CancelRoute(Id());
        route.clear();
        nextRoute = 0;
    }
    else if (returningHome && homeDistance <= .7)
    {
        returningHome = false;
    }

    if (UsesMonsterTactics())
    {
        const bool returnHome = (target && sanctuary) || returningHome;
        if (!UpdateMonsterTactics(dt, sanctuary ? nullptr : target, returnHome))
        {
            WorldPoint destination{homeX, homeY};
            if (!returnHome)
            {
                const double phase =
                    double(Hash(Id(), std::int64_t(m_Game.Time() / 8), m_Game.m_WorldSeed) % 6283)
                    * .001;
                destination = {homeX + std::cos(phase) * 2.5, homeY + std::sin(phase) * 2.5};
            }
            if (Length(WorldX() - destination.x, WorldY() - destination.y) > .5)
            {
                m_Game.MoveEnemy(*this, destination.x, destination.y, speed * .65f, dt);
            }
        }
        return;
    }
    const bool returning = sanctuary || distance > 8 || returningHome;
    const bool enraged = enemy.tier == 2 && enemy.health <= enemy.maxHealth * 0.4f;
    if (enemy.tier == 2)
    {
        if (enraged && !enemy.enraged)
        {
            m_Game.m_FireVfx.BossAttack(m_Game,
                                        enemy,
                                        FireVfx::BossPattern::Enrage,
                                        enemy.WorldPosition());
        }
        enemy.enraged = enraged;
        enemy.burstCooldown = (std::max)(0.0f, enemy.burstCooldown - dt);
        if (returning)
        {
            enemy.burstWindup = 0;
        }
        else if (enemy.burstWindup > 0)
        {
            enemy.burstWindup = (std::max)(0.0f, enemy.burstWindup - dt);
            if (enemy.burstWindup <= 0)
            {
                m_Game.m_FireVfx.BossAttack(m_Game,
                                            enemy,
                                            FireVfx::BossPattern::Volley,
                                            enemy.WorldPosition());
                const int count = enraged ? 12 : 8;
                const double startAngle = std::atan2(dy, dx);
                for (int i = 0; i < count; ++i)
                {
                    const double angle = startAngle + i * 6.283185307 / count;
                    auto& shot = m_Game.m_EnemyProjectiles.Spawn(m_Game,
                                                                 enemy.WorldX(),
                                                                 enemy.WorldY(),
                                                                 std::cos(angle),
                                                                 std::sin(angle),
                                                                 (enraged ? 18.0f : 14.0f)
                                                                     * DamageMultiplier(),
                                                                 8.0f,
                                                                 true);
                    shot.source = enemy.Id();
                    shot.bossVfx = true;
                }
                enemy.burstCooldown = enraged ? 3.0f : 4.5f;
            }
            return;
        }
        else if (enemy.burstCooldown <= 0 && distance < 8
                 && m_Game.ClearShot(WorldX(), WorldY(), targetX, targetY))
        {
            enemy.burstWindup = 0.9f;
            return;
        }
    }
    enemy.recovery = (std::max)(0.0f, enemy.recovery - dt);
    if (enemy.attackWindup > 0)
    {
        enemy.attackWindup = (std::max)(0.0f, enemy.attackWindup - dt);
        if (enemy.attackWindup <= 0)
        {
            m_Game.m_FireVfx.BossAttack(m_Game,
                                        enemy,
                                        FireVfx::BossPattern::Melee,
                                        enemy.WorldPosition(),
                                        ModelYaw());
            enemy.recovery = 1.15f;
            if (!sanctuary && distance < 1.2 && target
                && m_Game.ClearShot(WorldX(), WorldY(), target->WorldX(), target->WorldY()))
            {
                if (m_Game.m_NpcWorld)
                {
                    m_Game.m_NpcWorld->MonsterDamage(*target, enemy.damage);
                }
                else if (m_Game.m_Player.hitCooldown <= 0)
                {
                    m_Game.m_Player.health -= enemy.damage;
                    m_Game.m_Player.hitCooldown = 0.8f;
                    if (m_Game.m_Player.health <= 0)
                    {
                        m_Game.Die();
                    }
                }
            }
        }
        return;
    }

    if (returning)
    {
        dx = enemy.homeX - enemy.WorldX();
        dy = enemy.homeY - enemy.WorldY();
    }
    else if (distance < 0.90 && enemy.recovery <= 0
             && m_Game.ClearShot(WorldX(), WorldY(), targetX, targetY))
    {
        enemy.attackWindup = enemy.tier == 2 ? 0.65f : 0.5f;
        BeginAttackAnimation(dx, dy, enemy.attackWindup + Definition().attackRecovery);
        return;
    }

    const double travel = Length(dx, dy);
    const double aggro = enemy.tier == 0 ? 4.5 : 6.5;
    if (travel > (returning ? .7 : .05) && (returning || distance < aggro) && enemy.recovery <= 0)
    {
        const float speed = enemy.speed * (enraged ? 1.3f : 1.0f);
        m_Game.MoveEnemy(enemy,
                         returning ? enemy.homeX : targetX,
                         returning ? enemy.homeY : targetY,
                         speed,
                         dt);
    }
}

void EnemyActor::Draw(Renderer& r)
{
    if (alive)
    {
        if (UsesMonsterTactics())
        {
            m_Game.DrawMonsterIndicators(r, m_Game.Project(WorldX(), WorldY()), *this);
            if (DrawSpeciesModel(r))
            {
                return;
            }
        }
        if (!UsesMonsterTactics())
        {
            const int model = kind == MonsterKind::WitheredHollow  ? 0
                              : kind == MonsterKind::TaintedRaider ? 1
                                                                   : 2;
            const std::string prefix = "MON_0" + std::to_string(model) + "_";
            const std::string clip = burstWindup > 0 ? prefix + "Burst"
                                     : attackWindup > 0 || recovery > 0
                                         ? prefix + "Attack"
                                         : MovementClip(prefix.substr(0, prefix.size() - 1));
            float progress = -1;
            if (attackWindup > 0)
            {
                progress = (Definition().attackWindup - attackWindup)
                           / (Definition().attackWindup + Definition().attackRecovery);
            }
            else if (recovery > 0)
            {
                progress = 1 - recovery / (Definition().attackWindup + Definition().attackRecovery);
            }
            if (DrawModel(
                    r,
                    prefix,
                    [&]()
                    {
                        return m_Game.ModelAssets().Monster(model);
                    },
                    clip,
                    progress))
            {
                return;
            }
        }
        m_Game.DrawEnemyMesh(r, m_Game.Project(WorldX(), WorldY()), *this);
    }
}

void EnemyActor::DrawOverlay(Renderer& r)
{
    const auto& enemy = *this;
    const bool boss = enemy.Definition().boss;
    const Color bossColor =
        enemy.kind == MonsterKind::HighDemon ? Color(.86f, .55f, 1) : Color(.96f, .73f, .34f);
    const Color text = boss ? bossColor : Color(.82f, .84f, .78f);
    const Color panel(0.025f, 0.035f, 0.042f, 0.91f);

    if (!enemy.alive)
    {
        return;
    }

    Point p = m_Game.Project(enemy.WorldX(), enemy.WorldY());
    if (p.x < -80 || p.x > m_Game.m_Width + 80 || p.y < 0 || p.y > m_Game.m_Height + 130)
    {
        return;
    }
    const auto* model = m_Game.ModelAssets().MonsterSpecies(enemy.Definition().modelKey);
    const float height =
        (std::max)(enemy.Definition().visualHeight, model ? model->height * 40 : 0.0f) + 24;
    const std::string name = std::string(boss ? "[보스] Lv." : "Lv.") + std::to_string(scalingLevel)
                             + " " + enemy.Definition().name;
    const float nameScale = boss ? 1.05f : 1.0f;
    const float barWidth = (boss ? 84 : 48) * m_Game.m_Zoom;
    r.Text(p.x - r.TextWidth(name, nameScale) * .5f,
           p.y - height * m_Game.m_Zoom,
           name,
           text,
           nameScale);
    r.Rect(p.x - barWidth * .5f,
           p.y - (height - 17) * m_Game.m_Zoom,
           barWidth,
           4 * m_Game.m_Zoom,
           panel);
    r.Rect(p.x - barWidth * .5f,
           p.y - (height - 17) * m_Game.m_Zoom,
           barWidth * (enemy.health / enemy.maxHealth),
           4 * m_Game.m_Zoom,
           boss ? bossColor : Color(0.72f, 0.33f, 0.20f));
}
