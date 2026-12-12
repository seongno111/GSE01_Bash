#include "stdafx.h"
#include "FireVfx.h"
#include "Prototype.h"
#include "Renderer.h"
#include "GameRules.h"
#include "NpcWorld.h"
#include <algorithm>
#include <cmath>

namespace
{
    constexpr float Pi = 3.14159265f;
    constexpr float Radians = Pi / 180;
    constexpr int ProjectileRingShape = 14;
    constexpr int ProjectileTrailShape = 15;

    float EffectScale(float intensity)
    {
        return 1 + 1.5f * (intensity - 1);
    }

    WorldPoint Forward(WorldPoint origin, double yaw, float distance)
    {
        return {origin.x + std::sin(yaw) * distance, origin.y + std::cos(yaw) * distance};
    }

    std::array<float, 4> FireColor(float alpha, bool corrupted, float intensity = 1)
    {
        return corrupted ? std::array<float, 4>{2.6f * intensity,
                                                .12f * intensity,
                                                4.5f * intensity,
                                                alpha}
                         : std::array<float, 4>{4.5f * intensity,
                                                .85f * intensity,
                                                .065f * intensity,
                                                alpha};
    }
} // namespace

FireVfx::FireVfx()
{
    m_Instances.reserve(InstanceCapacity);
}

float FireVfx::Random()
{
    // Visual RNG has no relationship to combat, map generation, or NPC decisions.
    m_Random ^= m_Random << 13;
    m_Random ^= m_Random >> 17;
    m_Random ^= m_Random << 5;
    return float(m_Random & 0xffffff) / 16777216.0f;
}

void FireVfx::Update(float dt)
{
    if (!std::isfinite(dt) || dt <= 0)
    {
        return;
    }
    for (auto& p : m_Particles)
    {
        if (p.life <= 0)
        {
            continue;
        }
        p.life -= dt;
        p.position.x += p.velocity.x * dt;
        p.position.y += p.velocity.y * dt;
        p.height += p.lift * dt;
        p.lift -= (p.shape == 1 ? 3.0f : -.3f) * dt;
        if (p.height < 0)
        {
            p.life = 0;
        }
    }
    for (auto& e : m_Effects)
    {
        e.life = (std::max)(0.0f, e.life - dt);
    }
}

FireVfx::Particle* FireVfx::NewParticle()
{
    size_t searched = 0;
    while (m_Particles[m_ParticleCursor].life > 0 && searched < ParticleCapacity)
    {
        m_ParticleCursor = (m_ParticleCursor + 1) % ParticleCapacity;
        ++searched;
    }
    if (searched == ParticleCapacity)
    {
        ++m_Dropped;
        return nullptr;
    }
    auto& particle = m_Particles[m_ParticleCursor];
    m_ParticleCursor = (m_ParticleCursor + 1) % ParticleCapacity;
    particle = {};
    return &particle;
}

void FireVfx::Burst(WorldPoint position,
                    float height,
                    int count,
                    float speed,
                    bool corrupted,
                    float intensity)
{
    for (int i = 0; i < count; ++i)
    {
        auto* particle = NewParticle();
        if (!particle)
        {
            return;
        }
        auto& p = *particle;
        p.corrupted = corrupted;
        p.intensity = intensity;
        const float angle = Random() * 2 * Pi;
        const float velocity = (.25f + Random() * .75f) * speed;
        p.position = position;
        p.position.x += std::sin(angle) * .04;
        p.position.y += std::cos(angle) * .04;
        p.velocity = {std::sin(angle) * velocity, std::cos(angle) * velocity};
        p.height = height;
        p.lift = .3f + Random() * speed;
        p.duration = .25f + Random() * .5f;
        p.life = p.duration;
        p.size = .045f + Random() * .10f;
        p.seed = Random() * 100;
        p.shape = i % 4 == 0 ? 0 : 1;
        if (i % 7 == 0 && count >= 10)
        {
            p.shape = 6;
            p.duration = p.life = .8f;
            p.size = .22f;
            p.lift *= .3f;
        }
    }
}

void FireVfx::SlashFlames(WorldPoint origin,
                          double yaw,
                          float radius,
                          float halfAngle,
                          bool skill,
                          bool corrupted,
                          float intensity)
{
    const int count = skill ? 32 : 18;
    for (int i = 0; i < count; ++i)
    {
        auto* particle = NewParticle();
        if (!particle)
        {
            return;
        }
        auto& p = *particle;
        p.corrupted = corrupted;
        p.intensity = intensity;
        const double angle = yaw + (Random() * 2 - 1) * halfAngle;
        p.position = Forward(origin, angle, radius * (.65f + .25f * Random()));
        const float tangent = (skill ? 1.8f : 1.1f) * (.5f + Random());
        // Carry the fire along the blade sweep and let the ends peel outward.
        p.velocity = {std::cos(angle) * tangent + std::sin(angle) * .35,
                      -std::sin(angle) * tangent + std::cos(angle) * .35};
        p.height = .65f + Random() * .35f;
        p.lift = .4f + Random() * .9f;
        p.duration = .3f + Random() * .45f;
        p.life = p.duration;
        p.size = .09f + Random() * .13f;
        p.seed = Random() * 100;
        p.shape = i % 3 == 0 ? 1 : 0;
    }
}

void FireVfx::AddEffect(WorldPoint position,
                        double yaw,
                        float radius,
                        float halfAngle,
                        float height,
                        float duration,
                        int shape,
                        bool corrupted,
                        const std::array<float, 3>& glow,
                        float intensity)
{
    size_t searched = 0;
    while (m_Effects[m_EffectCursor].life > 0 && searched < EffectCapacity)
    {
        m_EffectCursor = (m_EffectCursor + 1) % EffectCapacity;
        ++searched;
    }
    if (searched == EffectCapacity)
    {
        ++m_Dropped;
        return;
    }
    auto& e = m_Effects[m_EffectCursor];
    m_EffectCursor = (m_EffectCursor + 1) % EffectCapacity;
    duration *= 1 + 1.15f * (intensity - 1);
    e = {position,
         yaw,
         height,
         radius,
         halfAngle,
         duration,
         duration,
         shape,
         corrupted,
         glow,
         intensity};
}

void FireVfx::HeroSkillBurst(const Prototype& game,
                             WorldPoint position,
                             float radius,
                             const std::array<float, 3>& glow)
{
    if (Visible(game, position, radius))
    {
        AddEffect(position, 0, (std::min)(radius, 6.0f), Pi, .03f, .7f, 2, false, glow);
        AddEffect(position, 0, .9f, Pi, .9f, .6f, 13, false, glow);
    }
}

void FireVfx::Hit(WorldPoint position,
                  float height,
                  float strength,
                  bool corrupted,
                  float intensity)
{
    Burst(position, height, int(9 * strength), 1.3f * strength, corrupted, intensity);
    AddEffect(position,
              0,
              .3f * strength * EffectScale(intensity),
              Pi,
              height,
              .22f,
              2,
              corrupted,
              {},
              intensity);
}

void FireVfx::Trail(WorldPoint position,
                    double dx,
                    double dy,
                    bool arrow,
                    bool corrupted,
                    float intensity,
                    bool ring)
{
    Burst(position, .98f, 2, .18f, corrupted, intensity);
    const float radius = ring ? .34f : (arrow ? .25f : .38f) * EffectScale(intensity);
    AddEffect(position,
              std::atan2(dx, dy),
              radius,
              Pi,
              .98f,
              ring ? .28f : .12f,
              ring ? ProjectileRingShape : ProjectileTrailShape,
              corrupted,
              {},
              intensity);
}

bool FireVfx::Visible(const Prototype& game, WorldPoint position, float radius) const
{
    const auto p = game.Project(position.x, position.y);
    const float margin = (radius * 60 + 180) * game.Zoom();
    return p.x + margin >= 0 && p.y + margin >= 0 && p.x - margin <= game.m_Width
           && p.y - margin <= game.m_Height;
}

void FireVfx::BossAttack(const Prototype& game,
                         const EnemyActor& boss,
                         BossPattern pattern,
                         WorldPoint position,
                         double yaw)
{
    const auto& stats = boss.Definition();
    if (!stats.boss || !boss.alive || !boss.EnabledInHierarchy()
        || !Visible(game, position, (std::max)(2.0f, stats.specialRadius)))
    {
        return;
    }
    const bool corrupted = boss.kind == MonsterKind::HighDemon;
    switch (pattern)
    {
    case BossPattern::Melee:
        AddEffect(position, yaw, stats.attackRange + .35f, .95f, .45f, .35f, 3, corrupted);
        SlashFlames(position, yaw, stats.attackRange + .2f, .95f, false, corrupted);
        Burst(Forward(position, yaw, stats.attackRange * .7f), .3f, 12, 1.4f, corrupted);
        break;
    case BossPattern::Volley:
        AddEffect(position,
                  0,
                  corrupted ? .85f : 1.7f,
                  Pi,
                  corrupted ? 1.1f : .03f,
                  .65f,
                  2,
                  corrupted);
        Burst(position, corrupted ? 1.1f : .05f, corrupted ? 22 : 30, 2.0f, corrupted);
        if (!corrupted)
        {
            AddEffect(position, 0, 1.7f, Pi, .02f, .75f, 5, false);
        }
        break;
    case BossPattern::Rift:
        AddEffect(position, 0, stats.specialRadius, Pi, .02f, 1.05f, 5, corrupted);
        AddEffect(position, 0, stats.specialRadius, Pi, .04f, .65f, 2, corrupted);
        AddEffect(position, 0, .8f, Pi, 1.6f, .9f, 13, corrupted);
        Burst(position, .05f, 38, 2.6f, corrupted);
        break;
    case BossPattern::Enrage:
        AddEffect(position, 0, 2.1f, Pi, .04f, .9f, 2, corrupted);
        AddEffect(position, 0, 1.5f, Pi, .025f, 1.1f, 4, corrupted);
        Burst(position, .35f, 28, 2.0f, corrupted);
        break;
    }
}

void FireVfx::BossProjectile(const Prototype& game,
                             WorldPoint position,
                             double dx,
                             double dy,
                             bool corrupted,
                             bool impact)
{
    if (!Visible(game, position, .5f))
    {
        return;
    }
    if (impact)
    {
        Hit(position, .98f, .8f, corrupted);
    }
    else
    {
        Trail(position, dx, dy, false, corrupted);
    }
}

void FireVfx::WeaponContact(HeroSkillKind kind,
                            WorldPoint origin,
                            double yaw,
                            float range,
                            float width,
                            bool skill,
                            int contact,
                            bool corrupted,
                            float intensity)
{
    switch (kind)
    {
    case HeroSkillKind::AshField:
        if (skill)
        {
            AddEffect(origin, yaw, width, Pi, .02f, .55f, 4, corrupted, {}, intensity);
            AddEffect(origin, yaw, width, Pi, .04f, .45f, 2, corrupted, {}, intensity);
            for (int i = 0; i < 10; ++i)
            {
                const auto point = Forward(origin, Random() * 2 * Pi, Random() * width);
                Burst(point, .05f, 3, .45f, corrupted, intensity);
            }
        }
        else
        {
            Hit(Forward(origin, yaw, .55f), 1.1f, .7f, corrupted, intensity);
        }
        break;
    case HeroSkillKind::ArrowFan:
        Burst(Forward(origin, yaw, .6f), 1.0f, skill ? 15 : 6, .65f, corrupted, intensity);
        AddEffect(origin, yaw, .7f, Pi, 1.0f, .18f, 7, corrupted, {}, intensity);
        break;
    case HeroSkillKind::GuardBreak:
        AddEffect(origin,
                  yaw,
                  range,
                  (skill ? width : 35) * Radians,
                  .65f,
                  .3f,
                  skill ? 2 : 3,
                  corrupted,
                  {},
                  intensity);
        if (!skill)
        {
            SlashFlames(origin, yaw, range, 35 * Radians, false, corrupted, intensity);
        }
        Burst(Forward(origin, yaw, 1.2f), .8f, skill ? 22 : 10, 1.6f, corrupted, intensity);
        break;
    case HeroSkillKind::Execution:
        AddEffect(origin,
                  yaw,
                  range,
                  (skill ? width : 65) * Radians,
                  .85f,
                  .35f,
                  3,
                  corrupted,
                  {},
                  intensity);
        SlashFlames(origin,
                    yaw,
                    range,
                    (skill ? width : 65) * Radians,
                    skill,
                    corrupted,
                    intensity);
        break;
    case HeroSkillKind::GroundSlam:
    {
        const auto impact = Forward(origin, yaw, 1.0f);
        const float radius = range * .72f;
        AddEffect(impact, yaw, radius, Pi, .015f, skill ? 1.1f : .7f, 5, corrupted, {}, intensity);
        Burst(impact, .05f, skill ? 38 : 16, 2.0f, corrupted, intensity);
        const int plumes = skill ? 7 : 3;
        for (int i = 0; i < plumes; ++i)
        {
            Burst(Forward(impact, Random() * 2 * Pi, (.15f + Random() * .6f) * radius),
                  .04f,
                  3,
                  .7f,
                  corrupted,
                  intensity);
        }
    }
    break;
    case HeroSkillKind::LongThrust:
        AddEffect(origin, yaw, range, Pi, .9f, .25f, 7, corrupted, {}, intensity);
        Burst(Forward(origin, yaw, range * .7f), .9f, skill ? 16 : 6, .7f, corrupted, intensity);
        break;
    case HeroSkillKind::Flurry:
        AddEffect(origin,
                  yaw + (contact % 2 ? -.045 : .045),
                  range,
                  Pi,
                  .9f,
                  .16f,
                  8,
                  corrupted,
                  {},
                  intensity);
        Burst(Forward(origin, yaw, range * .85f), .9f, skill ? 8 : 5, .45f, corrupted, intensity);
        break;
    case HeroSkillKind::Whirlwind:
        AddEffect(origin,
                  yaw + contact * Pi,
                  range,
                  (skill ? 180 : 75) * Radians,
                  .8f,
                  .4f,
                  3,
                  corrupted,
                  {},
                  intensity);
        SlashFlames(origin,
                    yaw + contact * Pi,
                    range,
                    (skill ? 180 : 75) * Radians,
                    skill,
                    corrupted,
                    intensity);
        break;
    }
}

void FireVfx::AddInstance(const FireVfxInstance& instance, const Renderer& renderer)
{
    const float extentX = std::abs(instance.xAxis[0]) + std::abs(instance.yAxis[0]);
    const float extentY = std::abs(instance.xAxis[1]) + std::abs(instance.yAxis[1]);
    if (instance.center[0] + extentX < 0 || instance.center[1] + extentY < 0
        || instance.center[0] - extentX > renderer.Width()
        || instance.center[1] - extentY > renderer.Height())
    {
        return;
    }
    if (m_Instances.size() < InstanceCapacity)
    {
        m_Instances.push_back(instance);
    }
    else
    {
        ++m_Dropped;
    }
}

void FireVfx::Draw(const Prototype& game, Renderer& renderer)
{
    m_Instances.clear();
    const float zoom = game.Zoom();
    const auto project = [&](WorldPoint point, float height)
    {
        auto p = game.Project(point.x, point.y);
        p.y -= height * 40 * zoom;
        return std::array<float, 2>{p.x, p.y};
    };
    const auto ground = [&](WorldPoint origin,
                            double yaw,
                            float radius,
                            float height,
                            int shape,
                            float phase,
                            float halfAngle,
                            float opacity,
                            bool corrupted,
                            const std::array<float, 3>& glow = {},
                            float intensity = 1)
    {
        FireVfxInstance instance;
        instance.center = project(origin, height);
        const float sideX = float(std::cos(yaw));
        const float sideY = -float(std::sin(yaw));
        const float forwardX = float(std::sin(yaw));
        const float forwardY = float(std::cos(yaw));
        instance.xAxis = {(sideX - sideY) * 40 * radius * zoom,
                          (sideX + sideY) * 20 * radius * zoom};
        instance.yAxis = {(forwardX - forwardY) * 40 * radius * zoom,
                          (forwardX + forwardY) * 20 * radius * zoom};
        instance.color = glow[0] > 0 ? std::array<float, 4>{glow[0], glow[1], glow[2], opacity}
                                     : FireColor(opacity, corrupted, intensity);
        instance.shape = {float(shape), phase, halfAngle, 3};
        AddInstance(instance, renderer);
    };
    const auto ring = [&](WorldPoint origin,
                          double yaw,
                          float height,
                          float radius,
                          float phase,
                          float opacity,
                          bool corrupted,
                          float intensity)
    {
        const float dx = float(std::sin(yaw) - std::cos(yaw));
        const float dy = float(std::sin(yaw) + std::cos(yaw)) * .5f;
        const float unit = radius * EffectScale(intensity) * 40 * zoom / std::hypot(dx, dy);
        FireVfxInstance instance;
        instance.center = project(origin, height);
        instance.xAxis = {-dy * unit, dx * unit};
        instance.yAxis = {dx * unit * .54f, dy * unit * .54f};
        instance.color = FireColor(opacity, corrupted, intensity);
        instance.shape = {float(ProjectileRingShape), phase, Pi, 0};
        AddInstance(instance, renderer);
    };

    // Persistent boss cues use analytic instances, never particles or per-frame meshes.
    // Submit them before transient pools so a busy fight cannot crowd out the boss markers.
    for (const auto& boss : game.m_Enemies)
    {
        const auto& stats = boss.Definition();
        if (!stats.boss || !boss.alive || !boss.EnabledInHierarchy())
        {
            continue;
        }
        const auto origin = boss.WorldPosition();
        const bool corrupted = boss.kind == MonsterKind::HighDemon;
        const bool enraged = boss.kind == MonsterKind::FieldWarden
                                 ? boss.health <= boss.maxHealth * .4f
                                 : boss.enraged;
        const float seed = float(boss.Id() % 997) * .17f;
        const float cycle = std::fmod(game.Time() * .18f + seed, 1.0f);
        const float radius = (std::max)(1.1f, stats.hitRadius * 2) * (enraged ? 1.12f : 1.0f);
        if (Visible(game, origin, radius))
        {
            ground(origin,
                   game.Time() * .22 + seed,
                   radius,
                   .025f,
                   9,
                   cycle,
                   Pi,
                   enraged ? .42f : .28f,
                   corrupted);
            ground(origin, 0, radius, .015f, 6, cycle, Pi, .045f, corrupted);
            for (int i = 0; i < 6; ++i)
            {
                const float phase = std::fmod(game.Time() * .45f + i / 6.0f + seed, 1.0f);
                const auto point =
                    Forward(origin, game.Time() * .5 + seed + i * Pi / 3, radius * .72f);
                const float size = (enraged ? 4.0f : 3.2f) * zoom;
                FireVfxInstance ember;
                ember.center = project(point, .12f + phase * .95f);
                ember.xAxis = {size, 0};
                ember.yAxis = {0, size * 2.2f};
                ember.color = FireColor(std::sin(phase * Pi) * .32f, corrupted);
                ember.shape = {0, phase, Pi, seed + i};
                AddInstance(ember, renderer);
            }
        }
        double yaw = boss.ModelYaw();
        const Actor* target = game.Scene().Find(boss.combatTarget);
        if (!target && !game.m_NpcWorld)
        {
            target = &game.Player();
        }
        if (target)
        {
            yaw = std::atan2(target->WorldX() - origin.x, target->WorldY() - origin.y);
        }
        const float extra = boss.UsesMonsterTactics()
                                ? std::clamp(game.Time() - boss.visualTimerSampleAt, 0.0f, .05f)
                                : 0;
        const auto charge = [extra](float timer, float duration)
        {
            return 1 - std::clamp((timer - extra) / (std::max)(.001f, duration), 0.0f, 1.0f);
        };
        if (boss.burstWindup > 0 && Visible(game, origin, 8))
        {
            const float phase = charge(boss.burstWindup, .9f);
            ground(origin,
                   yaw,
                   8,
                   .025f,
                   10,
                   phase,
                   enraged ? 12.0f : 8.0f,
                   .14f + phase * .18f,
                   corrupted);
        }
        if (!corrupted && boss.attackWindup > 0 && boss.burstWindup <= 0
            && Visible(game, origin, 1.4f))
        {
            ground(origin,
                   0,
                   1.4f,
                   .025f,
                   4,
                   charge(boss.attackWindup, stats.attackWindup),
                   Pi,
                   .22f,
                   false);
        }
        if (corrupted && boss.attackWindup > 0 && Visible(game, origin, stats.attackRange + 2))
        {
            const float phase = charge(boss.attackWindup, stats.attackWindup);
            const float halfAngle = (enraged ? 2 : 1) * .18f;
            ground(origin,
                   yaw,
                   stats.attackRange + 2,
                   .03f,
                   12,
                   phase,
                   halfAngle,
                   .15f + phase * .18f,
                   true);
        }
        if (boss.specialWindup > 0
            && (stats.ability == MonsterAbility::Rift || stats.ability == MonsterAbility::Slam)
            && Visible(game, boss.specialAim, stats.specialRadius))
        {
            const float phase = charge(boss.specialWindup, stats.specialWindup);
            ground(boss.specialAim,
                   0,
                   stats.specialRadius,
                   .025f,
                   11,
                   phase,
                   Pi,
                   .24f + phase * .20f,
                   corrupted);
            ground(origin, -game.Time(), .65f, 1.1f, 4, phase, Pi, .25f, corrupted);
        }
        if (boss.specialWindup > 0
            && (stats.ability == MonsterAbility::Charge || stats.ability == MonsterAbility::Pounce))
        {
            const float range = stats.ability == MonsterAbility::Pounce ? 3.0f : 6.0f;
            if (Visible(game, origin, range))
            {
                const double aimYaw =
                    std::atan2(boss.specialAim.x - origin.x, boss.specialAim.y - origin.y);
                const float phase = charge(boss.specialWindup, stats.specialWindup);
                ground(origin, aimYaw, range, .03f, 12, phase, .12f, .20f + phase * .20f, false);
            }
        }
        if (stats.ability == MonsterAbility::Ward
            && (boss.specialWindup > 0 || boss.guardRemaining > 0) && Visible(game, origin, radius))
        {
            const float phase =
                boss.guardRemaining > 0 ? 1.0f : charge(boss.specialWindup, stats.specialWindup);
            ground(origin, 0, radius * .85f, .6f, 4, phase, Pi, .2f + phase * .15f, false);
        }
    }

    if (game.m_NpcWorld)
    {
        for (size_t village = 0; village < Villages.size(); ++village)
        {
            const auto* hero = game.m_NpcWorld->VillageHero(village);
            if (!hero || !hero->HeroTitle() || !hero->vitals.alive || !hero->EnabledInHierarchy())
            {
                continue;
            }
            const auto origin = hero->WorldPosition();
            const auto& glow = hero->HeroTitle()->glow;
            if (Visible(game, origin, 1.2f))
            {
                const float cycle = std::fmod(game.Time() * .22f + float(village) * .13f, 1.0f);
                ground(origin, game.Time() * .32, 1.02f, .022f, 9, cycle, Pi, .29f, false, glow);
                for (int i = 0; i < 4; ++i)
                {
                    const float phase = std::fmod(game.Time() * .52f + i * .25f, 1.0f);
                    const auto point = Forward(origin, game.Time() * .65 + i * Pi / 2, .70f);
                    FireVfxInstance ember;
                    ember.center = project(point, .12f + phase * 1.05f);
                    ember.xAxis = {3.2f * zoom, 0};
                    ember.yAxis = {0, 7.0f * zoom};
                    ember.color = {glow[0], glow[1], glow[2], std::sin(phase * Pi) * .37f};
                    ember.shape = {0, phase, Pi, float(i + village * 4)};
                    AddInstance(ember, renderer);
                }
            }
            if (hero->heroCast != VillageHeroSkill::None)
            {
                const bool single = hero->heroCast == VillageHeroSkill::Revive
                                    || hero->heroCast == VillageHeroSkill::Hunt
                                    || hero->heroCast == VillageHeroSkill::Ambush;
                const float radius = single ? 1.0f : hero->heroCastRadius;
                if (Visible(game, hero->heroCastCenter, radius))
                {
                    const float phase =
                        std::clamp(float((game.m_NpcWorld->Time() - hero->heroCastStart)
                                         / (hero->heroCastEnd - hero->heroCastStart)),
                                   0.0f,
                                   1.0f);
                    ground(hero->heroCastCenter, 0, radius, .03f, 11, phase, Pi, .30f, false, glow);
                }
            }
        }
    }

    for (const auto& shot : game.m_EnemyProjectiles)
    {
        if (!shot.bossVfx || !shot.alive || !shot.EnabledInHierarchy())
        {
            continue;
        }
        FireVfxInstance flame;
        flame.center = project(shot.WorldPosition(), .98f);
        flame.xAxis = {6 * zoom, 0};
        flame.yAxis = {0, 10 * zoom};
        flame.color = FireColor(.92f, shot.corruptedVfx);
        flame.shape = {0, std::fmod(game.Time() * 2 + float(shot.Id() % 19), 1.0f), Pi, 7};
        AddInstance(flame, renderer);
    }
    for (const auto& shot : game.m_Projectiles)
    {
        if (!shot.alive || !shot.EnabledInHierarchy() || shot.fireVfxIntensity <= 1)
        {
            continue;
        }
        ring(shot.WorldPosition(),
             std::atan2(shot.directionX, shot.directionY),
             .98f,
             .38f,
             0,
             .87f,
             shot.corruptedVfx,
             shot.fireVfxIntensity);
    }

    // A small charcoal haze goes behind the emissive shapes.
    const auto particles = [&](bool smoke)
    {
        for (const auto& p : m_Particles)
        {
            if (p.life <= 0 || (p.shape == 6) != smoke)
            {
                continue;
            }
            const float phase = 1 - p.life / p.duration;
            const float fade = (1 - phase) * (1 - phase);
            const float size =
                p.size * EffectScale(p.intensity) * 40 * zoom * (smoke ? 1 + phase * 2 : 1);
            FireVfxInstance instance;
            instance.center = project(p.position, p.height);
            instance.xAxis = {size * (p.shape == 1 ? .18f : 1), 0};
            instance.yAxis = {0, size * (p.shape == 1 ? 2.3f : 1.7f)};
            if (p.shape == 1)
            {
                const float dx = float(p.velocity.x - p.velocity.y) * 40;
                const float dy = float(p.velocity.x + p.velocity.y) * 20 - p.lift * 40;
                const float length = (std::max)(.001f, std::hypot(dx, dy));
                instance.xAxis = {-dy / length * size * .18f, dx / length * size * .18f};
                instance.yAxis = {dx / length * size * 2.3f, dy / length * size * 2.3f};
            }
            instance.color = smoke ? std::array<float, 4>{.025f, .015f, .012f, fade * .30f}
                                   : FireColor(fade * .8f, p.corrupted, p.intensity);
            instance.shape = {float(p.shape), phase, Pi, p.seed};
            AddInstance(instance, renderer);
        }
    };
    particles(true);
    for (const auto& e : m_Effects)
    {
        if (e.life <= 0)
        {
            continue;
        }
        const float phase = 1 - e.life / e.duration;
        const float fade = 1 - phase;
        const float radius = e.shape == 4 || e.shape == 5 || e.shape == 7 || e.shape == 8
                                     || e.shape == 13 || e.shape == ProjectileTrailShape
                                     || e.shape == ProjectileRingShape
                                 ? e.radius
                                 : e.radius * (.45f + .55f * phase);
        if (e.shape == ProjectileRingShape)
        {
            ring(e.position,
                 e.yaw,
                 e.height,
                 radius * (1 + .45f * phase),
                 phase,
                 .64f * fade * fade,
                 e.corrupted,
                 e.intensity);
        }
        else if (e.shape == 13)
        {
            FireVfxInstance instance;
            instance.center = project(e.position, e.height);
            instance.xAxis = {radius * 40 * zoom, 0};
            instance.yAxis = {0, radius * 80 * zoom};
            const float opacity = (1 - phase) * .85f;
            instance.color = e.glow[0] > 0
                                 ? std::array<float, 4>{e.glow[0], e.glow[1], e.glow[2], opacity}
                                 : FireColor(opacity, e.corrupted, e.intensity);
            instance.shape = {13, phase, Pi, 5};
            AddInstance(instance, renderer);
        }
        else if (e.shape == 7 || e.shape == 8 || e.shape == ProjectileTrailShape)
        {
            // Project a narrow strip along the actual world-space thrust/flight direction.
            const auto a = project(e.position, e.height);
            const auto b = project(Forward(e.position, e.yaw, radius), e.height);
            const float dx = b[0] - a[0];
            const float dy = b[1] - a[1];
            const float length = (std::max)(.001f, std::hypot(dx, dy));
            FireVfxInstance instance;
            instance.center = {(a[0] + b[0]) * .5f, (a[1] + b[1]) * .5f};
            const float thickness = (e.shape == 8 ? 2.5f : 5.0f) * zoom * EffectScale(e.intensity);
            instance.xAxis = {-dy / length * thickness, dx / length * thickness};
            instance.yAxis = {dx * .5f, dy * .5f};
            instance.color = FireColor(fade * .9f, e.corrupted, e.intensity);
            instance.shape = {e.shape == 8 ? 8.0f : 1.0f, phase, Pi, 0};
            if (e.shape != ProjectileTrailShape && e.intensity > 1)
            {
                auto afterimage = instance;
                afterimage.center[0] -= dx * .12f;
                afterimage.center[1] -= dy * .12f;
                afterimage.xAxis[0] *= 1.65f;
                afterimage.xAxis[1] *= 1.65f;
                afterimage.color[3] *= .32f;
                afterimage.shape[1] *= .6f;
                AddInstance(afterimage, renderer);
            }
            AddInstance(instance, renderer);
        }
        else
        {
            const float size = radius * (1 + .40f * (e.intensity - 1));
            if (e.shape == 3 && e.intensity > 1)
            {
                ground(e.position,
                       e.yaw - .16,
                       size * 1.12f,
                       e.height,
                       e.shape,
                       phase * .6f,
                       e.halfAngle,
                       fade * .25f,
                       e.corrupted,
                       e.glow,
                       e.intensity);
            }
            ground(e.position,
                   e.yaw,
                   size,
                   e.height,
                   e.shape,
                   phase,
                   e.halfAngle,
                   fade * .8f,
                   e.corrupted,
                   e.glow,
                   e.intensity);
        }
    }

    const auto& player = game.Player();
    const bool corrupted = player.corruption >= GameRules::MutationThreshold;
    const auto& skill = HeroWeapons[player.weapon].skill;
    const auto& cast = player.skillCast;
    if (cast.startedAt < 0 && player.attackReleaseAt >= 0)
    {
        const float elapsed = game.Time() - player.weaponAttackStart;
        const float duration = player.attackReleaseAt - player.weaponAttackStart;
        const float charge = std::clamp(elapsed / (std::max)(.001f, duration), 0.0f, 1.0f);
        const auto position = Forward(player.WorldPosition(), player.ModelYaw(), .45f);
        const float scale = zoom * EffectScale(player.attackVfxIntensity);
        FireVfxInstance flame;
        flame.center = project(position, 1.05f);
        flame.xAxis = {(3 + charge * 3) * scale, 0};
        flame.yAxis = {0, (6 + charge * 6) * scale};
        flame.color = FireColor(.35f + .35f * charge, corrupted, player.attackVfxIntensity);
        flame.shape = {0, charge, Pi, 2};
        AddInstance(flame, renderer);
    }
    if (cast.startedAt >= 0)
    {
        const float elapsed = game.Time() - cast.startedAt;
        const float charge =
            cast.contacts.empty() ? 0 : std::clamp(elapsed / cast.contacts.front(), 0.0f, 1.0f);
        if (cast.nextHit == 0)
        {
            const auto center =
                skill.kind == HeroSkillKind::AshField ? cast.center : player.WorldPosition();
            const float radius = skill.kind == HeroSkillKind::AshField
                                     ? skill.width
                                     : (.5f + charge * .3f) * EffectScale(cast.vfxIntensity);
            ground(center,
                   cast.yaw,
                   radius,
                   .02f,
                   4,
                   charge,
                   Pi,
                   .2f + .3f * charge,
                   corrupted,
                   {},
                   cast.vfxIntensity);
        }
    }
    particles(false);
    renderer.DrawFireVfx(m_Instances, m_Dropped);
}
