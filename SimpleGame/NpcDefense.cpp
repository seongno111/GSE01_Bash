#include "stdafx.h"
#include "NpcWorld.h"
#include "Prototype.h"

#include <algorithm>
#include <cmath>
#include <limits>

using namespace GameRules;

NpcWorld::ThreatAssessment NpcWorld::AssessThreats(const NpcActor& npc) const
{
    ThreatAssessment result;
    const auto position = npc.WorldPosition();
    if (InsideSanctuary(position.x, position.y))
    {
        return result;
    }
    double nearest = npc.SightRange();
    double nearestObjective = nearest;
    for (const auto& memory : npc.knowledge)
    {
        if (!memory.hostile || memory.source != "시야 목격" || m_Time - memory.seenAt > 1.6
            || !Alive(memory.entity) || InsideSanctuary(memory.position.x, memory.position.y))
        {
            continue;
        }
        const double distance =
            Length(position.x - memory.position.x, position.y - memory.position.y);
        if (distance > npc.SightRange())
        {
            continue;
        }
        ++result.count;
        if (memory.entity >= 10000)
        {
            const auto* enemy = static_cast<const EnemyActor*>(Resolve(memory.entity));
            result.boss |= enemy && enemy->Definition().boss;
            if (enemy && npc.mission.type == VillageMission::BossHunt && !npc.mission.returning
                && enemy->outpost == int(npc.mission.destination)
                && (enemy->Definition().boss || distance <= nearestObjective))
            {
                result.objective = &memory;
                nearestObjective = enemy->Definition().boss ? -1 : distance;
            }
        }
        if (distance <= nearest)
        {
            nearest = distance;
            result.closest = &memory;
        }
    }
    return result;
}

bool NpcWorld::NeedsRetreat(const NpcActor& npc, const ThreatAssessment& threat) const
{
    const auto& v = npc.vitals;
    const float health = v.health / v.maxHealth;
    const bool pressured = threat.boss || threat.count >= 3;
    const float threshold =
        .27f + npc.profile.caution * .09f + (npc.mode == NpcMode::Evacuate ? .08f : 0.0f);
    return health < threshold || v.morale < .18f
           || (pressured && (health < .5f || v.fatigue > .82f || v.morale < .32f));
}

void NpcWorld::RequestCombatSupport(NpcActor& npc, const ThreatAssessment& threat)
{
    if (!threat.closest || npc.vitals.frenzy || m_Time < npc.nextSupportCall
        || (npc.supportCall.expires > m_Time && npc.mode != NpcMode::Evacuate))
    {
        return;
    }
    const auto& v = npc.vitals;
    if (npc.mode != NpcMode::Evacuate && threat.count < 2 && !threat.boss
        && v.health >= v.maxHealth * .65f && v.morale >= .50f && v.fatigue < .75f)
    {
        return;
    }
    constexpr double CallRange = 14;
    constexpr size_t MaxResponders = 3;
    npc.nextSupportCall = m_Time + 12;
    const auto origin = npc.WorldPosition();
    const auto enemy = threat.closest->entity;
    std::vector<std::pair<double, NpcActor*>> eligible;
    for (ActorId id : NearbyNpcs(origin, CallRange))
    {
        auto* ally = static_cast<NpcActor*>(m_Game.Scene().Find(id));
        if (!ally || ally == &npc || ally->mode == NpcMode::Evacuate
            || ally->mode == NpcMode::Combat || ally->supportCall.expires > m_Time
            || !HealingAlly(npc, ally->Entity()) || !Hostile(*ally, enemy)
            || ally->vitals.health < ally->vitals.maxHealth * .55f || ally->vitals.morale < .35f
            || ally->vitals.fatigue > .85f)
        {
            continue;
        }
        const double distance = Length(origin.x - ally->WorldX(), origin.y - ally->WorldY());
        if (distance <= CallRange)
        {
            eligible.emplace_back(distance, ally);
        }
    }
    std::sort(eligible.begin(),
              eligible.end(),
              [](const auto& a, const auto& b)
              {
                  return a.first == b.first ? a.second->Entity() < b.second->Entity()
                                            : a.first < b.first;
              });
    const size_t count = (std::min)(MaxResponders, eligible.size());
    for (size_t i = 0; i < count; ++i)
    {
        auto& ally = *eligible[i].second;
        // A shout gives the caller's position. The helper still needs sight to attack.
        ally.supportCall = {npc.Entity(), enemy, origin, m_Time + 14};
        ally.nextSense = m_Time;
        ally.nextDecision = m_Time;
    }
    RecordWorldEvent("support_call",
                     npc.profile.name + " 지원 요청 · 응답 " + std::to_string(count) + "명 · 위협 "
                         + std::to_string(threat.count) + "개체",
                     origin,
                     &npc,
                     count ? eligible.front().second : nullptr);
}

WorldPoint NpcWorld::RetreatPoint(const NpcActor& npc, WorldPoint enemy) const
{
    const auto origin = npc.WorldPosition();
    const double fromEnemy = Length(origin.x - enemy.x, origin.y - enemy.y);
    const double away = std::atan2(origin.y - enemy.y, origin.x - enemy.x);
    const WorldPoint shrine{NearestShrine(origin.x), NearestShrine(origin.y)};
    WorldPoint best = origin;
    double bestScore = -std::numeric_limits<double>::infinity();
    const auto failed = npc.failedUntil.find({NpcAction::Flee, NoNpcEntity});
    const bool avoidPrevious = npc.execution.action == NpcAction::Flee
                               && failed != npc.failedUntil.end() && m_Time < failed->second;
    const auto consider = [&](WorldPoint point, bool shelter)
    {
        const double travel = Length(point.x - origin.x, point.y - origin.y);
        const double separation = Length(point.x - enemy.x, point.y - enemy.y);
        if (travel < 1 || separation < fromEnemy + (shelter ? .25 : 1.5)
            || (avoidPrevious
                && Length(point.x - npc.execution.destination.x,
                          point.y - npc.execution.destination.y)
                       < 1)
            || !Walkable(point.x, point.y))
        {
            return;
        }
        const double score = separation - travel * .25 + (shelter ? 10 : 0)
                             + (m_Game.ClearMovement(origin, point, .2) ? 6 : 0);
        if (score > bestScore)
        {
            best = point;
            bestScore = score;
        }
    };
    if (Length(shrine.x - origin.x, shrine.y - origin.y) <= 13)
    {
        const double angle = std::atan2(origin.y - shrine.y, origin.x - shrine.x);
        for (double offset : {0.0, .7, -.7})
        {
            consider({shrine.x + std::cos(angle + offset) * 1.9,
                      shrine.y + std::sin(angle + offset) * 1.9},
                     true);
        }
    }
    // Try direct and oblique retreats first. The existing pathfinder routes around obstructions.
    const double turn = npc.failedActions % 2 ? .32 : -.32;
    for (double distance : {8.0, 4.0})
    {
        for (double offset : {0.0, turn, -turn, turn * 2, -turn * 2})
        {
            consider({origin.x + std::cos(away + offset) * distance,
                      origin.y + std::sin(away + offset) * distance},
                     false);
        }
    }
    return best;
}

bool NpcWorld::RespondToThreat(NpcActor& npc, const ThreatAssessment& threat, float dt)
{
    const auto& run = npc.execution;
    const bool active = run.phase != NpcPhase::Complete;
    const bool helping = npc.supportCall.expires > m_Time;
    if (!threat.closest && !helping)
    {
        if (active && run.tactical && run.action != NpcAction::Flee
            && run.phase != NpcPhase::Recover)
        {
            ResetNpcAction(npc);
        }
        return false;
    }
    const bool retreat = npc.mode == NpcMode::Evacuate;
    const auto* targetMemory = threat.objective ? threat.objective : threat.closest;
    const bool attacking = run.action == NpcAction::Attack || run.action == NpcAction::Raid;
    const auto canEngage = [&](NpcEntity target)
    {
        const auto failed = npc.failedUntil.find({NpcAction::Attack, target});
        return (failed == npc.failedUntil.end() || m_Time >= failed->second) && Visible(npc, target);
    };
    const bool switchTarget =
        active && attacking && !retreat && threat.objective && run.target != targetMemory->entity
        && (run.phase == NpcPhase::Prepare || run.phase == NpcPhase::Approach)
        && canEngage(targetMemory->entity);
    if (active && !retreat
        && ((attacking && !switchTarget && (Alive(run.target) || run.phase == NpcPhase::Recover))
            || run.action == NpcAction::Bless || run.action == NpcAction::Heal))
    {
        Execute(npc, dt);
        return true;
    }

    const NpcAction action = retreat          ? NpcAction::Flee
                             : threat.closest ? NpcAction::Attack
                                              : NpcAction::Patrol;
    bool canAttack = !retreat && targetMemory && (switchTarget || canEngage(targetMemory->entity));
    if (!retreat && !canAttack && threat.objective && threat.closest
        && threat.closest != threat.objective)
    {
        targetMemory = threat.closest;
        canAttack = canEngage(targetMemory->entity);
    }
    const bool samePlan =
        active && run.tactical
        && (retreat ? (run.action == NpcAction::Flee || run.action == NpcAction::Guard)
                    : !canAttack
                          && (run.action == NpcAction::Patrol || run.action == NpcAction::Guard));
    if (samePlan)
    {
        Execute(npc, dt);
        return true;
    }
    if (active)
    {
        ResetNpcAction(npc);
    }
    if (m_Time < npc.nextDecision)
    {
        return true;
    }
    const auto origin = npc.WorldPosition();
    NpcCandidate choice;
    choice.action = action;
    choice.allowed = true;
    choice.base = choice.weight = 100;
    choice.probability = 1;
    if (retreat)
    {
        choice.destination = RetreatPoint(npc, threat.closest->position);
        choice.reason = "부상·사기·피로를 고려해 안전한 방향으로 도주";
        if (Length(choice.destination.x - origin.x, choice.destination.y - origin.y) < 1)
        {
            choice.action = NpcAction::Guard;
            choice.reason = "퇴로를 찾는 동안 제자리 방어";
        }
    }
    else if (threat.closest)
    {
        choice.target = targetMemory->entity;
        choice.destination = targetMemory->position;
        choice.reason =
            helping ? "아군 지원 요청에 응해 적과 교전" : "관측한 적에게 직업별 무기로 대응";
        if (!canAttack)
        {
            // Path around the last sighting without attacking a target behind cover.
            choice.target = NoNpcEntity;
            choice.action = NpcAction::Patrol;
            choice.reason = "시야를 되찾기 위해 마지막 관측 지점으로 이동";
        }
    }
    else
    {
        choice.destination = npc.supportCall.position;
        choice.reason = "지원 요청이 들린 위치로 이동";
        if (Length(choice.destination.x - origin.x, choice.destination.y - origin.y) < 1)
        {
            choice.action = NpcAction::Guard;
            choice.destination = origin;
            choice.reason = "지원 요청 위치에서 적을 수색";
        }
    }
    if (Start(npc, choice))
    {
        npc.execution.tactical = true;
        ++npc.decisions;
        npc.lastRoll = 0;
        npc.candidates = {choice};
        npc.lastResult = choice.reason;
        LogDecision(npc);
    }
    else
    {
        npc.nextDecision = m_Time + .4;
    }
    return true;
}
