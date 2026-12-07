#include "stdafx.h"
#include "Prototype.h"
#include "GameRules.h"
#include "HeroWeapons.h"

#include <algorithm>
#include <cmath>

using namespace GameRules;

PlayerActor::PlayerActor(Prototype& game)
    : GameActor(game, "Player", TickGroup::Player, ActorLayer::World)
{
    SetLocalPosition(2, 1);
}

void PlayerActor::Update(float dt)
{
    attack = (std::max)(0.0f, attack - dt);
    hitCooldown = (std::max)(0.0f, hitCooldown - dt);

    shotCooldown = (std::max)(0.0f, shotCooldown - dt);
    skillCooldown = (std::max)(0.0f, skillCooldown - dt);
    magnetTime = (std::max)(0.0f, magnetTime - dt);
    if (m_Game.m_WeaponShopOpen || m_Game.m_QuestVillage >= 0)
    {
        if (weaponAttackStart >= 0)
        {
            ResetAnimation();
        }
        walking = false;
        running = false;
        m_LastMoveScale = 0;
        m_SprintRequested = false;
        return;
    }
    const auto& keys = m_Game.m_Keys;
    const bool manual =
        !m_Game.m_WorldMapOpen && (keys['w'] || keys['a'] || keys['s'] || keys['d']);
    if (manual)
    {
        m_Game.CancelMapTravel();
    }
    const bool sprint = WantsToRun();
    if (sprint)
    {
        CancelAttacks();
    }
    const float movementScale = UpdateBackCarry(dt, sprint);
    if (m_Game.UpdateWeaponSkill())
    {
        walking = false;
        running = false;
        m_LastMoveScale = 0;
        return;
    }
    const float right = manual ? float(keys['d']) - float(keys['a']) : 0;
    const float down = manual ? float(keys['s']) - float(keys['w']) : 0;
    const double dx = right + down;
    const double dy = down - right;
    const double length = Distance(dx, dy);
    const WorldPoint previous = WorldPosition();
    if (length > 0)
    {
        const double speed = PlayerWalkSpeed * movementScale;
        double remaining = speed * dt;
        // Keep collision checks close together even while running at a low frame rate.
        while (remaining > 0)
        {
            const double step = (std::min)(remaining, PlayerMoveStep);
            m_Game.MoveActor(*this, dx / length * step, dy / length * step, PlayerRadius);
            remaining -= step;
        }
    }
    else if (m_Game.m_MapDestination && movementScale > 0)
    {
        m_Game.UpdateMapTravel(dt, movementScale);
    }
    const double traveled = Distance(WorldX() - previous.x, WorldY() - previous.y);
    walking = traveled > 0.00001;
    running = walking && sprint;
    m_LastMoveScale =
        dt > 0 ? static_cast<float>(
                     std::clamp(traveled / (PlayerWalkSpeed * dt), 0.0, PlayerRunMultiplier))
               : 0;
    if (weaponAttackStart >= 0 && attackMutant != (corruption >= MutationThreshold))
    {
        ResetAnimation();
    }
    if (attackReleaseAt >= 0)
    {
        double x = 0;
        double y = 0;
        if (m_Game.TargetPosition(x, y, attackTarget))
        {
            AimAttackAnimation(x - WorldX(), y - WorldY());
        }
    }
    if (weapon == 1 && weaponAttack && attackReleaseAt >= 0)
    {
        const auto* visual = m_Game.ModelAssets().HeroWeaponActions(HeroWeapons[weapon].key);
        const float rate = weaponAttack->duration / weaponAttackDuration;
        if (visual && (m_Game.Time() - weaponAttackStart) * rate >= visual->cancelAfter)
        {
            double x = 0;
            double y = 0;
            if (!m_Game.TargetPosition(x, y, attackTarget)
                || Distance(x - WorldX(), y - WorldY()) > range
                || !m_Game.ClearShot(WorldX(), WorldY(), x, y))
            {
                // Lower from the drawn pose when the locked target can no longer be hit.
                weaponAttack = &visual->cancel;
                weaponAttackStart = m_Game.Time();
                weaponAttackDuration = visual->cancel.duration / rate;
                attackReleaseAt = -1;
                shotCooldown = (std::max)(shotCooldown, weaponAttackDuration);
                BeginAttackAnimation(std::sin(ModelYaw()),
                                     std::cos(ModelYaw()),
                                     weaponAttackDuration,
                                     true);
            }
        }
    }
    if (attackReleaseAt >= 0 && m_Game.Time() >= attackReleaseAt)
    {
        m_Game.ResolvePlayerAttack();
    }
    m_Game.SelectTarget();
    if (CanUseWeapons() && (autoFire || (!m_Game.m_WorldMapOpen && keys[' '])) && shotCooldown <= 0)
    {
        m_Game.FireProjectile();
    }
}

void PlayerActor::Draw(Renderer& r)
{
    const auto pose = SpritePose();
    const bool mutant = corruption >= MutationThreshold;
    const auto* corrupted = m_Game.ModelAssets().CorruptedHero(HeroWeapons[weapon].key);
    const bool heroForm = !mutant || corrupted;
    std::string clip =
        !heroForm ? (pose.attackProgress >= 0 ? "MON_03_Attack" : MovementClip("MON_03", running))
        : pose.attackProgress >= 0 ? "HERO_AttackLongsword"
                                   : MovementClip("HERO", running);
    float progress = pose.attackProgress;
    const char* skillClip = nullptr;
    float spinYaw = 0;
    if (heroForm)
    {
        if (const auto* visual = m_Game.ModelAssets().HeroWeaponActions(HeroWeapons[weapon].key))
        {
            // Shared run remains the fallback when the back-carry pack is unavailable.
            clip = running ? "HERO_Run" : visual->prefix + (pose.moving ? "_Walk" : "_Ready");
            if (progress >= 0 && weaponAttack)
            {
                float time = progress * weaponAttack->duration;
                for (const auto& stage : weaponAttack->stages)
                {
                    clip = stage.clip;
                    // Aim is a short hold from a longer loop, not an accelerated full loop.
                    progress = std::clamp(time / stage.clipDuration, 0.0f, 1.0f);
                    if (time < stage.duration)
                    {
                        break;
                    }
                    time -= stage.duration;
                }
            }
            else
            {
                progress = -1;
            }
        }
    }
    if (!mutant && skillCast.startedAt >= 0)
    {
        const auto& skill = HeroWeapons[weapon].skill;
        const float elapsed = m_Game.Time() - skillCast.startedAt;
        skillClip = skillCast.clip;
        progress = std::clamp(elapsed / skillCast.duration, 0.0f, 1.0f);
        if (const auto* visual = m_Game.ModelAssets().HeroWeaponActions(HeroWeapons[weapon].key))
        {
            clip = visual->attacks.front().stages.back().clip;
        }
        if (!skillClip && skill.kind == HeroSkillKind::Whirlwind)
        {
            spinYaw = 12.5663706f * std::clamp((elapsed - .15f) / .8f, 0.0f, 1.0f);
        }
    }
    const auto* carry =
        !mutant ? m_Game.ModelAssets().HeroBackCarry(HeroWeapons[weapon].key) : nullptr;
    const bool carryModel = carry && m_CarryPhase != CarryPhase::Ready;
    float fade = progress >= 0 ? 0.0f : .12f;
    if (carry && m_CarryPhase != CarryPhase::Ready)
    {
        skillClip = nullptr;
        spinYaw = 0;
        if (m_CarryPhase == CarryPhase::Running)
        {
            clip = carry->run;
            progress = std::fmod(m_CarryRunTime, carry->runDuration) / carry->runDuration;
            // The stow endpoint is exactly run time zero, with no gait phase substitution.
            fade = 0;
        }
        else
        {
            clip = carry->stow;
            progress = m_CarryTime / carry->duration;
            // ModelRenderPose blends the displayed body without delaying the stow clock.
            fade = 0;
        }
    }
    if (DrawModel(
            r,
            std::string(carryModel ? "player/back-carry/"
                        : mutant   ? "player/mutated/"
                                   : "player/")
                + HeroWeapons[weapon].key,
            [&]()
            {
                if (carryModel)
                {
                    return carry->model;
                }
                if (mutant)
                {
                    return corrupted ? *corrupted : m_Game.ModelAssets().Monster(3);
                }
                const auto equipped =
                    m_Game.ModelAssets().HeroWeaponModel(HeroWeapons[weapon].key, true);
                return equipped ? equipped : m_Game.ModelAssets().Player();
            },
            clip,
            progress,
            Color(),
            fade,
            skillClip,
            spinYaw))
    {
        return;
    }
    m_Game.DrawCharacter(r, m_Game.Project(WorldX(), WorldY()), corruption, false, SpritePose());
}

void PlayerActor::ResetAnimation()
{
    GameActor::ResetAnimation();
    CancelAttacks();
    m_CarryPhase = CarryPhase::Ready;
    m_CarryTime = m_CarryRunTime = 0;
    m_CarryWeapon = -1;
    m_SprintElapsed = m_SprintStartScale = m_LastMoveScale = 0;
    m_SprintRequested = false;
    m_CarryBlend.asset.reset();
    m_CarryBlend.startedAt = -1;
}

bool PlayerActor::WantsToRun() const
{
    if (m_Game.m_WeaponShopOpen || m_Game.m_QuestVillage >= 0)
    {
        return false;
    }
    const auto& keys = m_Game.m_Keys;
    // Map travel uses the same stow, acceleration and attack lock as manual sprinting.
    return m_Game.m_MapDestination.has_value()
           || (m_Game.m_RunHeld && !m_Game.m_WorldMapOpen
               && (keys['d'] != keys['a'] || keys['s'] != keys['w']));
}

bool PlayerActor::CanUseWeapons() const
{
    // Input callbacks can arrive before Update has refreshed the actual movement state.
    return !m_Game.m_WeaponShopOpen && m_Game.m_QuestVillage < 0
           && m_CarryPhase == CarryPhase::Ready && !running && !WantsToRun();
}

float PlayerActor::UpdateBackCarry(float dt, bool sprint)
{
    constexpr float RunScale = static_cast<float>(PlayerRunMultiplier);
    const auto* visual = corruption < MutationThreshold
                             ? m_Game.ModelAssets().HeroBackCarry(HeroWeapons[weapon].key)
                             : nullptr;
    if (m_CarryWeapon != weapon)
    {
        m_CarryPhase = CarryPhase::Ready;
        m_CarryTime = m_CarryRunTime = 0;
        m_CarryWeapon = weapon;
        m_SprintRequested = false;
    }
    float movementScale = 1;
    if (sprint)
    {
        if (!m_SprintRequested)
        {
            m_SprintElapsed = 0;
            // Preserve an existing walk instead of restarting acceleration from a standstill.
            m_SprintStartScale = std::clamp(m_LastMoveScale, 0.0f, RunScale);
        }
        m_SprintElapsed += dt;
        const float t = std::clamp(m_SprintElapsed / .3f, 0.0f, 1.0f);
        const float weight = visual ? visual->MovementWeight(m_SprintElapsed) : t * t * (3 - 2 * t);
        movementScale = m_SprintStartScale + (RunScale - m_SprintStartScale) * weight;
    }
    m_SprintRequested = sprint;
    if (!visual)
    {
        m_CarryPhase = CarryPhase::Ready;
        m_CarryTime = m_CarryRunTime = 0;
        return movementScale;
    }
    if (sprint)
    {
        if (m_CarryPhase == CarryPhase::Ready)
        {
            m_CarryPhase = CarryPhase::Stowing;
            m_CarryTime = 0;
            CancelAttacks();
        }
        else if (m_CarryPhase == CarryPhase::Drawing)
        {
            // Reversing a cancelled stow resumes from its current pose.
            m_CarryPhase = CarryPhase::Stowing;
        }
    }
    else if (m_CarryPhase == CarryPhase::Stowing || m_CarryPhase == CarryPhase::Running)
    {
        if (m_CarryPhase == CarryPhase::Running)
        {
            m_CarryTime = visual->duration;
        }
        m_CarryPhase = CarryPhase::Drawing;
    }
    switch (m_CarryPhase)
    {
    case CarryPhase::Stowing:
        m_CarryTime = (std::min)(visual->duration, m_CarryTime + dt);
        if (m_CarryTime >= visual->duration)
        {
            m_CarryPhase = CarryPhase::Running;
            m_CarryRunTime = 0;
        }
        break;
    case CarryPhase::Running:
        m_CarryRunTime += dt;
        break;
    case CarryPhase::Drawing:
        // No separate draw clip was delivered; reverse the same authored attachment path.
        m_CarryTime = (std::max)(0.0f, m_CarryTime - dt);
        if (m_CarryTime <= 0)
        {
            m_CarryPhase = CarryPhase::Ready;
        }
        break;
    default:
        break;
    }
    return movementScale;
}

void PlayerActor::CancelAttacks()
{
    CancelAttackAnimation();
    skillCast = {};
    weaponAttack = nullptr;
    weaponAttackStart = -1;
    weaponAttackDuration = 0;
    attackReleaseAt = -1;
    attackTarget = InvalidActor;
    attackWeapon = -1;
    nextAttack = 0;
    attack = 0;
}

const Models::Pose& PlayerActor::ModelRenderPose(const Models::ModelInstance& model,
                                                 const Models::Pose& pose)
{
    auto& blend = m_CarryBlend;
    const auto& asset = *model.asset;
    const auto* visual = corruption < MutationThreshold
                             ? m_Game.ModelAssets().HeroBackCarry(HeroWeapons[weapon].key)
                             : nullptr;
    const Models::Pose* target = &FallbackBackCarryPose(model, pose);
    if (visual && visual->model.asset == model.asset && m_CarryPhase == CarryPhase::Drawing)
    {
        blend.composed = *target;
        const int gait = walking ? visual->walk : visual->idle;
        const auto& clip = asset.animations.at(gait);
        const float time = walking ? SpritePose().walkCycle * clip.duration : m_Game.Time();
        Models::SamplePose(asset, gait, time, blend.gait);
        for (int node : visual->lowerBody)
        {
            blend.composed.local[node] = blend.gait.local[node];
        }
        Models::UpdateWorldPose(asset, blend.composed);
        target = &blend.composed;
    }
    const bool drawingGaitChanged = m_CarryPhase == CarryPhase::Drawing && blend.moving != walking;
    if (blend.asset != model.asset || blend.phase != m_CarryPhase || blend.weapon != weapon
        || drawingGaitChanged)
    {
        blend.startedAt = -1;
        const bool stowEndpoint = blend.phase == CarryPhase::Stowing
                                  && m_CarryPhase == CarryPhase::Running
                                  && blend.asset == model.asset;
        if (visual && blend.asset && blend.weapon == weapon && !stowEndpoint
            && (blend.phase != CarryPhase::Ready || m_CarryPhase != CarryPhase::Ready))
        {
            if (blend.asset == model.asset)
            {
                blend.from = blend.displayed;
            }
            else
            {
                blend.from = *target;
                // Variants share the body rig, but contain different mesh/bind corrections for gear.
                // Keep target equipment transforms so the authored grip and lamp are not corrected twice.
                for (int node : asset.skins.at(0).joints)
                {
                    const auto& name = asset.nodes[node].name;
                    if (name == "weapon_l" || name == "weapon_r" || name == "lamp_pivot"
                        || name == "lamp_body")
                    {
                        continue;
                    }
                    const auto source = blend.asset->nodeByName.find(name);
                    if (source != blend.asset->nodeByName.end())
                    {
                        blend.from.local[node] = blend.displayed.local[source->second];
                    }
                }
            }
            blend.startedAt = m_Game.Time();
        }
    }
    if (visual && blend.startedAt >= 0 && visual->blendSeconds > 0)
    {
        const float t = (m_Game.Time() - blend.startedAt) / visual->blendSeconds;
        if (t < 1)
        {
            Models::BlendPose(asset, blend.from, *target, t * t * (3 - 2 * t), blend.composed);
            target = &blend.composed;
        }
        else
        {
            blend.startedAt = -1;
        }
    }
    // The simulation thread owns these reusable pose buffers; snapshots copy only the final pose.
    blend.asset = model.asset;
    blend.phase = m_CarryPhase;
    blend.weapon = weapon;
    blend.moving = walking;
    blend.displayed = *target;
    return blend.displayed;
}

const Models::Pose& PlayerActor::FallbackBackCarryPose(const Models::ModelInstance& model,
                                                       const Models::Pose& pose)
{
    if (!running || model.asset->animationByName.count("HERO_RunBackCarry"))
    {
        return pose;
    }
    auto& carry = m_BackCarry;
    const auto& asset = *model.asset;
    if (carry.asset != model.asset || carry.weapon != weapon)
    {
        carry.asset = model.asset;
        carry.weapon = weapon;
        carry.chest = -1;
        carry.bone = -1;
        carry.children.clear();
        carry.arrows.clear();
        const auto chest = asset.nodeByName.find("chest");
        const bool bow = HeroWeapons[weapon].skill.kind == HeroSkillKind::ArrowFan;
        auto bone = asset.nodeByName.find(bow ? "weapon_carry_l" : "weapon_carry_r");
        if (bone == asset.nodeByName.end())
        {
            bone = asset.nodeByName.find(bow ? "weapon_l" : "weapon_r");
        }
        if (chest != asset.nodeByName.end() && bone != asset.nodeByName.end())
        {
            carry.chest = chest->second;
            carry.bone = bone->second;
            Models::SamplePose(asset, -1, 0, carry.pose);
            auto orientation = carry.pose.world[carry.bone];
            orientation[12] = orientation[13] = orientation[14] = 0;
            Models::Transform mount;
            // glTF: +Y is up, -Z is behind the body. Keep long weapons clear of the ground.
            const auto kind = HeroWeapons[weapon].skill.kind;
            const bool longWeapon =
                kind == HeroSkillKind::AshField || kind == HeroSkillKind::LongThrust;
            const float tilt = kind == HeroSkillKind::ArrowFan ? .25f : -.40f;
            // The original sword's bind mesh points down and forward; align it with the back.
            const float pitch = kind == HeroSkillKind::Whirlwind ? .78539816f : 0;
            mount.translation = {.10f, longWeapon ? .95f : 1.18f, -.40f, 0};
            mount.rotation = {std::sin(pitch * .5f) * std::cos(tilt * .5f),
                              std::sin(pitch * .5f) * std::sin(tilt * .5f),
                              std::cos(pitch * .5f) * std::sin(tilt * .5f),
                              std::cos(pitch * .5f) * std::cos(tilt * .5f)};
            carry.mount = Models::Multiply(Models::Inverse(carry.pose.world[carry.chest]),
                                           Models::Multiply(mount.LocalMatrix(), orientation));
            for (int node : asset.evaluationOrder)
            {
                for (int parent = asset.nodes[node].parent; parent >= 0;
                     parent = asset.nodes[parent].parent)
                {
                    if (parent == carry.bone)
                    {
                        carry.children.push_back(node);
                        break;
                    }
                }
            }
            for (int node : model.nodes)
            {
                if (asset.nodes[node].morphCount > 0
                    && asset.nodes[node].name.find("Arrow") != std::string::npos)
                {
                    carry.arrows.push_back(node);
                }
            }
        }
    }
    if (carry.bone < 0)
    {
        return pose;
    }
    // Reuse vector storage and existing GPU geometry; never modify a shared model/clip.
    carry.pose = pose;
    carry.pose.world[carry.bone] = Models::Multiply(pose.world[carry.chest], carry.mount);
    for (int node : carry.children)
    {
        carry.pose.world[node] = Models::Multiply(carry.pose.world[asset.nodes[node].parent],
                                                  carry.pose.local[node].LocalMatrix());
    }
    for (int node : carry.arrows)
    {
        carry.pose.morphWeights[node][0] = 1;
    }
    return carry.pose;
}
