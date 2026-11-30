#include "stdafx.h"
#include "Prototype.h"
#include "GameRules.h"
#include "Villages.h"

#include <algorithm>
#include <cmath>

using namespace GameRules;

GameActor::GameActor(Prototype& game, const std::string& name, TickGroup tick, ActorLayer layer)
    : Actor(name, tick, layer),
      m_Game(game)
{
}

UnitSpritePose GameActor::SpritePose() const
{
    UnitSpritePose pose;
    const float now = m_Game.Time();
    pose.locomotionWeight = m_LocomotionWeight;
    pose.moving = m_LocomotionWeight > 0.001f;
    pose.walkCycle = m_WalkCycle;
    pose.facingLeft = m_FacingLeft;
    const float elapsed = now - m_AttackAnimationStart;
    if (m_AttackAnimationStart >= 0 && elapsed >= 0 && elapsed < m_AttackAnimationDuration)
    {
        pose.attackProgress = std::clamp(elapsed / m_AttackAnimationDuration, 0.0f, 1.0f);
        pose.facingLeft = m_AttackFacingLeft;
    }
    return pose;
}

void GameActor::RecordMovement(double dx, double dy)
{
    if (!std::isfinite(dx) || !std::isfinite(dy))
    {
        return;
    }
    const double distance = std::hypot(dx, dy);
    if (distance <= 0.00001)
    {
        return;
    }
    const float now = m_Game.Time();
    // Accumulate collision-resolved travel. Visual time advances separately every
    // frame, so 20 Hz AI does not make limbs jump from one pose to the next.
    m_TravelDistance += float(distance);
    m_HeadingTravelX += dx;
    m_HeadingTravelY += dy;
    m_LastMovementTime = now;
    const double screenX = dx - dy;
    if (std::abs(screenX) > distance * 0.15)
    {
        m_FacingLeft = screenX < 0;
    }
}

void GameActor::UpdateVisual(float dt)
{
    if (!std::isfinite(dt) || dt <= 0)
    {
        return;
    }
    m_TravelWindow += dt;
    if (m_TravelWindow >= 0.10f)
    {
        m_TargetSpeed = m_TravelDistance / m_TravelWindow;
        m_TravelDistance = 0;
        m_TravelWindow = 0;
    }

    // Bridge one skipped path-node tick; settle smoothly when actually stopped.
    const bool active = m_LastMovementTime >= 0 && m_Game.Time() - m_LastMovementTime <= 0.12f;
    // A frame can contain several collision substeps or fixed AI updates. Use their net travel.
    const bool hasHeading = std::hypot(m_HeadingTravelX, m_HeadingTravelY) > .00001;
    const bool attacking = m_AttackAnimationStart >= 0
                           && m_Game.Time() - m_AttackAnimationStart < m_AttackAnimationDuration;
    if (attacking && m_LockAttackHeading)
    {
        m_TargetModelYaw = m_AttackModelYaw;
    }
    else if (hasHeading)
    {
        // glTF faces +Z: the model forward becomes (sin(yaw), cos(yaw)) on world X/Y.
        m_TargetModelYaw = static_cast<float>(std::atan2(m_HeadingTravelX, m_HeadingTravelY));
    }
    else if (!active && m_AttackAnimationStart >= 0
             && m_Game.Time() - m_AttackAnimationStart < m_AttackAnimationDuration)
    {
        m_TargetModelYaw = m_AttackModelYaw;
    }
    m_HeadingTravelX = 0;
    m_HeadingTravelY = 0;
    if (m_ModelYaw != m_TargetModelYaw)
    {
        // Yaw-only shortest-arc rotation is the ground-plane equivalent of quaternion SLERP.
        constexpr float TwoPi = 6.283185307f;
        const float delta = std::remainder(m_TargetModelYaw - m_ModelYaw, TwoPi);
        m_ModelYaw = std::abs(delta) < .0001f
                         ? m_TargetModelYaw
                         : std::remainder(m_ModelYaw + delta * (1 - std::exp(-18 * dt)), TwoPi);
    }
    const float targetSpeed = active ? m_TargetSpeed : 0;
    m_VisualSpeed += (targetSpeed - m_VisualSpeed) * (1 - std::exp(-12 * dt));
    const float targetWeight = active ? 1.0f : 0.0f;
    m_LocomotionWeight += (targetWeight - m_LocomotionWeight) * (1 - std::exp(-14 * dt));
    if (!active && m_LocomotionWeight < 0.001f)
    {
        m_LocomotionWeight = 0;
        m_VisualSpeed = 0;
    }

    // One full cycle contains two alternating steps. Normal walking is about
    // 1 Hz; sprinting is capped at 1.8 Hz instead of the former nearly 3 Hz.
    constexpr float StrideLength = 3.6f;
    const float cyclesPerSecond = std::clamp(m_VisualSpeed / StrideLength, 0.0f, 1.8f);
    m_WalkCycle = std::fmod(m_WalkCycle + cyclesPerSecond * dt, 1.0f);
}

void GameActor::AimAttackAnimation(double directionX, double directionY)
{
    if (std::isfinite(directionX) && std::isfinite(directionY)
        && std::hypot(directionX, directionY) > .00001)
    {
        m_AttackModelYaw = static_cast<float>(std::atan2(directionX, directionY));
    }
    else
    {
        m_AttackModelYaw = m_TargetModelYaw;
    }
    const double screenX = directionX - directionY;
    if (std::abs(screenX) > 0.00001)
    {
        m_FacingLeft = screenX < 0;
    }
    m_AttackFacingLeft = m_FacingLeft;
}

void GameActor::BeginAttackAnimation(double directionX,
                                     double directionY,
                                     float duration,
                                     bool lockHeading)
{
    AimAttackAnimation(directionX, directionY);
    m_AttackAnimationStart = m_Game.Time();
    m_LockAttackHeading = lockHeading;
    m_AttackAnimationDuration = (std::max)(0.01f, duration);
}

void GameActor::StunFor(float seconds)
{
    m_StunnedUntil = (std::max)(m_StunnedUntil, m_Game.Time() + seconds);
}

bool GameActor::IsStunned() const
{
    return m_Game.Time() < m_StunnedUntil;
}

void GameActor::ResetAnimation()
{
    m_StunnedUntil = 0;
    m_WalkCycle = 0;
    m_TravelWindow = 0;
    m_TravelDistance = 0;
    m_TargetSpeed = 0;
    m_VisualSpeed = 0;
    m_LocomotionWeight = 0;
    m_LastMovementTime = -1;
    m_AttackAnimationStart = -1;
    m_AttackAnimationDuration = 0;
    m_LockAttackHeading = false;
    m_FacingLeft = false;
    m_AttackFacingLeft = false;
    m_HeadingTravelX = 0;
    m_HeadingTravelY = 0;
    m_ModelYaw = 0;
    m_TargetModelYaw = 0;
    m_AttackModelYaw = 0;
}

void GameActor::CancelAttackAnimation()
{
    // Keep locomotion phase and facing when combat is interrupted by sprinting.
    m_AttackAnimationStart = -1;
    m_AttackAnimationDuration = 0;
    m_LockAttackHeading = false;
}

std::string GameActor::MovementClip(const std::string& prefix, bool running) const
{
    return prefix + (SpritePose().moving ? (running ? "_Run" : "_Walk") : "_Idle");
}

bool GameActor::InView() const
{
    const Point p = m_Game.Project(WorldX(), WorldY());
    const float margin = 250 * m_Game.m_Zoom;
    return p.x >= -margin && p.x <= m_Game.m_Width + margin && p.y >= -margin
           && p.y <= m_Game.m_Height + 400 * m_Game.m_Zoom;
}

TerrainActor::TerrainActor(Prototype& game, WorldTileData tile)
    : GameActor(game, "Terrain", TickGroup::None, ActorLayer::Ground),
      m_Tile(tile)
{
}

void TerrainActor::Draw(Renderer& r)
{
    m_Game.DrawTile(r, m_Tile, m_Game.Project(WorldX(), WorldY()));
}

PropActor::PropActor(Prototype& game, int kind, unsigned seed)
    : GameActor(game, "Prop", TickGroup::None, ActorLayer::World),
      m_Kind(kind),
      m_Seed(seed)
{
}

void PropActor::Draw(Renderer& r)
{
    if (!m_PropModelChecked)
    {
        const auto position = WorldPosition();
        const int village = VillageAt(position);
        if (village >= 0)
        {
            const auto& town = Villages[size_t(village)];
            unsigned variant = m_Seed;
            if (m_Kind == 7)
            {
                const auto x = std::int64_t(
                    std::llround((position.x - town.center.x + VillageHalfExtent) / 4));
                const auto y = std::int64_t(
                    std::llround((position.y - town.center.y + VillageHalfExtent) / 4));
                variant = static_cast<unsigned>((x + y) & 1);
            }
            const auto visual = m_Game.ModelAssets().VillageProp(town.id, m_Kind, variant);
            if (visual.model)
            {
                m_PropModel = visual.model;
                m_PropModelScale = visual.scale;
                const float outward = VillageOutwardYaw(position, town);
                m_PropModelYaw = m_Kind == 2 ? outward : outward + 3.141592654f;
            }
        }
        if (!m_PropModel)
        {
            m_PropModel = m_Game.ModelAssets().GameProp(m_Kind);
        }
        m_PropModelChecked = true;
    }
    if (r.DrawModel(m_PropModel,
                    nullptr,
                    m_Game.Project(WorldX(), WorldY()),
                    m_Game.Zoom() * m_PropModelScale,
                    m_PropModelYaw,
                    false))
    {
        return;
    }
    m_Game.DrawProp(r, m_Game.Project(WorldX(), WorldY()), m_Kind, m_Seed);
}

double PropActor::ColliderRadius() const
{
    if (m_Kind == 7 || m_Kind == 8)
    {
        return 1.15;
    }
    if (m_Kind == 9)
    {
        return 0.6;
    }
    if (m_Kind == 5)
    {
        return 2.15;
    }
    if (m_Kind == 6)
    {
        return 0.55;
    }
    return m_Kind == 2 ? 0.62 : 0.36;
}

VillageGateActor::VillageGateActor(Prototype& game, const std::string& village, float yaw)
    : GameActor(game, "VillageGate/" + village, TickGroup::None, ActorLayer::World),
      m_Village(village),
      m_Yaw(yaw)
{
}

void VillageGateActor::Draw(Renderer& renderer)
{
    if (!m_Checked)
    {
        m_Visual = m_Game.ModelAssets().VillageGate(m_Village);
        m_Checked = true;
    }
    renderer.DrawModel(m_Visual.model,
                       nullptr,
                       m_Game.Project(WorldX(), WorldY()),
                       m_Game.Zoom() * m_Visual.scale,
                       m_Yaw,
                       false);
}

AtmosphereActor::AtmosphereActor(Prototype& game, bool ash, int index)
    : GameActor(game, ash ? "Ash" : "Fog", TickGroup::None, ActorLayer::Atmosphere),
      m_Ash(ash),
      m_Index(index)
{
}

void AtmosphereActor::Draw(Renderer& r)
{
    const int i = m_Index;
    const WorldPoint offset = WorldPosition();
    if (m_Ash)
    {
        const float x =
            std::fmod(float(i * 137) + m_Game.m_Time * (8 + i % 5), float(m_Game.m_Width));
        const float y =
            std::fmod(float(i * 83) + m_Game.m_Time * (3 + i % 3), float(m_Game.m_Height));
        r.Rect(x + float(offset.x),
               y + float(offset.y),
               1.5f,
               1.5f,
               Color(0.68f, 0.72f, 0.66f, 0.20f));
    }
    else
    {
        const float x = std::fmod(i * 311.0f + m_Game.m_Time * 9, m_Game.m_Width + 600.0f) - 300;
        const float y = float(i % 3) * m_Game.m_Height / 3.0f + 80;
        r.Glow({x + float(offset.x), y + float(offset.y)},
               360,
               90,
               Color(0.39f, 0.49f, 0.49f, 0.028f));
    }
}

RangeIndicatorActor::RangeIndicatorActor(Prototype& game)
    : GameActor(game, "Range", TickGroup::None, ActorLayer::Effects)
{
}

void RangeIndicatorActor::Draw(Renderer& r)
{
    if (m_Game.m_Player.autoFire || m_Game.m_Keys[' '])
    {
        for (int i = 0; i < 64; ++i)
        {
            const double angle = i * 6.283185307 / 64;
            const Point p = m_Game.Project(WorldX() + std::cos(angle) * m_Game.m_Player.range,
                                           WorldY() + std::sin(angle) * m_Game.m_Player.range);
            r.Rect(p.x, p.y, 2, 2, Color(0.76f, 0.65f, 0.38f, 0.35f));
        }
    }
}

HUDActor::HUDActor(Prototype& game)
    : GameActor(game, "HUD", TickGroup::None, ActorLayer::HUD)
{
}

void HUDActor::Draw(Renderer& r)
{
    const WorldPoint offset = WorldPosition();
    const Renderer::ScopedTranslation translation(r, {float(offset.x), float(offset.y)});
    m_Game.Interface(r);
}
