#include "stdafx.h"
#include "NpcWorld.h"
#include "Outposts.h"
#include "Prototype.h"

#include <algorithm>
#include <cmath>
#include <limits>

using namespace GameRules;

bool NpcWorld::HeroVillageThreat(const NpcActor& npc, WorldPoint position) const
{
    if (!npc.HeroTitle() || npc.vitals.frenzy)
    {
        return false;
    }
    const auto center = Villages[size_t(npc.heroVillage)].center;
    const auto nearVillage = [&](WorldPoint point, double margin)
    {
        return std::abs(point.x - center.x) <= VillageHalfExtent + margin
               && std::abs(point.y - center.y) <= VillageHalfExtent + margin;
    };
    return nearVillage(npc.WorldPosition(), npc.SightRange()) && nearVillage(position, 10);
}

NpcWorld::ThreatAssessment NpcWorld::AssessThreats(const NpcActor& npc) const
{
    ThreatAssessment result;
    const auto position = npc.WorldPosition();
    const bool sheltered = InsideSanctuary(position.x, position.y);
    if (sheltered && (!npc.HeroTitle() || npc.vitals.health < npc.vitals.maxHealth * .20f))
    {
        return result;
    }
    double nearest = npc.SightRange();
    double nearestObjective = nearest;
    double nearestVillageThreat = std::numeric_limits<double>::infinity();
    for (const auto& memory : npc.knowledge)
    {
        if (!memory.hostile || (memory.source != "시야 목격" && memory.source != "마을 경계")
            || m_Time - memory.seenAt > 1.6 || !Alive(memory.entity)
            || InsideSanctuary(memory.position.x, memory.position.y))
        {
            continue;
        }
        const double distance =
            Length(position.x - memory.position.x, position.y - memory.position.y);
        const bool defending = HeroVillageThreat(npc, memory.position);
        if (!defending && memory.source == "마을 경계")
        {
            continue;
        }
        if (defending)
        {
            const auto center = Villages[size_t(npc.heroVillage)].center;
            const double distanceToVillage =
                Length(center.x - memory.position.x, center.y - memory.position.y);
            if (distanceToVillage < nearestVillageThreat)
            {
                nearestVillageThreat = distanceToVillage;
                result.villageThreat = &memory;
            }
        }
        if (sheltered || distance > npc.SightRange())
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
    if (!result.closest)
    {
        result.closest = result.villageThreat;
    }
    return result;
}

bool NpcWorld::NeedsRetreat(const NpcActor& npc, const ThreatAssessment& threat) const
{
    const auto& v = npc.vitals;
    const float health = v.health / v.maxHealth;
    if (m_Time < npc.cooldown[size_t(NpcAction::Flee)]
        || InsideSanctuary(npc.WorldX(), npc.WorldY()))
    {
        return false;
    }
    if (threat.villageThreat)
    {
        return health < .20f;
    }
    const bool pressured = threat.boss || threat.count >= 3;
    const float threshold =
        .27f + npc.profile.caution * .09f + (npc.mode == NpcMode::Evacuate ? .08f : 0.0f);
    return health < threshold || v.morale < .18f
           || (pressured && (health < .5f || v.fatigue > .82f || v.morale < .32f));
}

void NpcWorld::RequestCombatSupport(NpcActor& npc, const ThreatAssessment& threat)
{
    if (!threat.closest || npc.mode != NpcMode::Combat || npc.supportCall.expires > m_Time)
    {
        return;
    }
    const auto& v = npc.vitals;
    if (threat.count < 2 && !threat.boss && v.health >= v.maxHealth * .65f && v.morale >= .50f
        && v.fatigue < .75f)
    {
        return;
    }
    CallForSupport(npc, threat.closest->entity, threat.count, false);
}

void NpcWorld::CallForSupport(NpcActor& npc, NpcEntity enemy, unsigned threats, bool atHome)
{
    if (npc.vitals.frenzy || (!atHome && m_Time < npc.nextSupportCall))
    {
        return;
    }
    const double callRange = atHome ? 28 : 14;
    constexpr size_t MaxResponders = 3;
    const auto origin = npc.WorldPosition();
    WorldPoint searchPoint = origin;
    if (atHome)
    {
        const auto* pursuer = Alive(enemy) ? Resolve(enemy) : nullptr;
        if (!pursuer || InsideSanctuary(pursuer->WorldX(), pursuer->WorldY())
            || Length(origin.x - pursuer->WorldX(), origin.y - pursuer->WorldY()) >= callRange)
        {
            return;
        }
        searchPoint = pursuer->WorldPosition();
    }
    npc.nextSupportCall = m_Time + 12;
    size_t responders = 0;
    std::vector<std::pair<double, NpcActor*>> eligible;
    for (ActorId id : NearbyNpcs(origin, callRange))
    {
        auto* ally = static_cast<NpcActor*>(m_Game.Scene().Find(id));
        if (ally && ally->vitals.alive && ally->profile.village == npc.profile.village
            && ally->supportCall.expires > m_Time && ally->supportCall.threat == enemy)
        {
            if (++responders >= MaxResponders)
            {
                return;
            }
            continue;
        }
        if (!ally || ally == &npc || ally->mode == NpcMode::Evacuate
            || ally->mode == NpcMode::Combat || ally->supportCall.expires > m_Time
            || ally->cooldown[size_t(NpcAction::Guard)] > m_Time
            || !HealingAlly(npc, ally->Entity()) || (enemy && !Hostile(*ally, enemy))
            || (atHome
                && (ally->profile.village != npc.profile.village
                    || VillageAt(ally->WorldPosition()) != int(npc.profile.village)
                    || ally->mission.type != VillageMission::None || ally->heroJourney >= 0))
            || ally->vitals.health < ally->vitals.maxHealth * .55f || ally->vitals.morale < .35f
            || ally->vitals.fatigue > .85f)
        {
            continue;
        }
        const double distance = Length(origin.x - ally->WorldX(), origin.y - ally->WorldY());
        if (distance <= callRange)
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
    const size_t count = (std::min)(MaxResponders - responders, eligible.size());
    for (size_t i = 0; i < count; ++i)
    {
        auto& ally = *eligible[i].second;
        // Search the reported location. The helper still needs sight to attack.
        ally.supportCall = {npc.Entity(), enemy, searchPoint, m_Time + (atHome ? 24 : 14)};
        ally.nextSense = m_Time;
        ally.nextDecision = m_Time;
    }
    RecordWorldEvent(
        atHome ? "retreat_support" : "support_call",
        npc.profile.name
            + (atHome ? " · 소속 마을에 지원 요청 · 응답 " : " · 전투 지원 요청 · 응답 ")
            + std::to_string(count) + "명 · 위협 " + std::to_string(threats) + "개체",
        origin,
        &npc,
        count ? eligible.front().second : nullptr);
}

bool NpcWorld::UpdateBossHuntRetreat(NpcActor& npc, const ThreatAssessment& threat, float dt)
{
    auto& run = npc.execution;
    auto& v = npc.vitals;
    const auto origin = npc.WorldPosition();
    const auto target = npc.mission.destination;
    const auto base = m_Outposts[target].forwardCamp;
    if (!run.IsTacticalRetreat())
    {
        if (npc.mode != NpcMode::Evacuate)
        {
            return false;
        }
        NpcCandidate choice;
        choice.action = NpcAction::Flee;
        choice.destination = base;
        choice.allowed = true;
        if (!Start(npc, choice))
        {
            return false;
        }
        run.tactical = true;
        run.phase = NpcPhase::Approach;
        run.phaseUntil = m_Time;
        npc.mission.regrouping = true;
        npc.mission.pathFailures = 0;
        npc.supportCall = {};
        npc.nextSupportCall = m_Time;
        npc.lastResult = "체력 위기로 전선기지 후퇴";
        RecordWorldEvent("boss_hunt_retreat",
                         npc.profile.name + " · " + Outposts[target].name + " 전선기지로 후퇴",
                         origin,
                         &npc);
    }
    npc.mode = NpcMode::Evacuate;
    if (threat.closest)
    {
        CallForSupport(npc, threat.closest->entity, threat.count, false);
    }
    if (Length(origin.x - base.x, origin.y - base.y) > 2)
    {
        if (m_Time < run.phaseUntil)
        {
            return true;
        }
        const auto travel = Travel(npc, base, dt);
        if (travel == TravelResult::Unreachable)
        {
            ++npc.mission.pathFailures;
            npc.nextPath = 0;
            run.phaseUntil = m_Time + 1.5;
        }
        else if (travel == TravelResult::Moving)
        {
            npc.mission.pathFailures = 0;
        }
        return true;
    }
    if (run.phase == NpcPhase::Approach)
    {
        m_Game.CancelRoute(npc.Id());
        npc.path.clear();
        npc.pathIndex = 0;
        EstablishForwardCamp(npc);
        run.phase = NpcPhase::Recover;
        run.phaseUntil = m_Time + 3;
        npc.lastResult = "전선기지에서 부상 치료 중";
    }
    if (!threat.closest || Length(origin.x - threat.closest->position.x,
                                  origin.y - threat.closest->position.y) >= 4)
    {
        v.health = (std::min)(v.maxHealth, v.health + v.maxHealth * dt * .05f);
        v.fatigue = (std::max)(0.0f, v.fatigue - dt * .05f);
        v.morale = (std::min)(1.0f, v.morale + dt * .025f);
    }
    if (m_Time >= run.phaseUntil && m_Time >= npc.mission.serviceUntil
        && v.health >= v.maxHealth * .80f)
    {
        ResetNpcAction(npc);
        npc.mission.regrouping = false;
        npc.mode = threat.closest ? NpcMode::Combat : NpcMode::Daily;
        npc.nextSense = m_Time;
        npc.lastResult = "전선기지에서 회복 후 토벌 복귀";
        RecordWorldEvent("boss_hunt_rejoin",
                         npc.profile.name + " · " + Outposts[target].name + " 토벌 원정에 복귀",
                         origin,
                         &npc);
    }
    return true;
}

WorldPoint NpcWorld::VillageRetreatPoint(const NpcActor& npc, bool repath) const
{
    const auto center = Villages[npc.profile.village].center;
    const auto origin = npc.WorldPosition();
    // The sanctuary's central altar is solid. Aim for the open paths around it.
    constexpr WorldPoint offsets[] = {{1.7, 0}, {0, 1.7}, {-1.7, 0}, {0, -1.7}};
    WorldPoint best = repath ? npc.execution.destination : WorldPoint{center.x + 1.7, center.y};
    double nearest = std::numeric_limits<double>::infinity();
    for (const auto offset : offsets)
    {
        const WorldPoint point{center.x + offset.x, center.y + offset.y};
        if (repath
            && Length(point.x - npc.execution.destination.x, point.y - npc.execution.destination.y)
                   < .1)
        {
            continue;
        }
        const double distance = Length(point.x - origin.x, point.y - origin.y);
        if (distance < nearest && Walkable(point.x, point.y))
        {
            nearest = distance;
            best = point;
        }
    }
    return best;
}

bool NpcWorld::UpdateVillageRetreat(NpcActor& npc, const ThreatAssessment& threat, float dt)
{
    auto& run = npc.execution;
    auto& mission = npc.mission;
    const bool bossHunt = mission.type == VillageMission::BossHunt;
    if (bossHunt && !mission.returning)
    {
        return UpdateBossHuntRetreat(npc, threat, dt);
    }

    const bool returning = bossHunt && mission.returning;
    const bool retreating = run.IsTacticalRetreat();
    if (!retreating && !returning && npc.mode != NpcMode::Evacuate)
    {
        return false;
    }
    if (!retreating)
    {
        if (npc.heroJourney >= 0 && npc.heroJourneyTarget && !npc.heroReturning)
        {
            DeferRevival(npc, "위험으로 성소 대피");
        }
        NpcCandidate choice;
        choice.action = NpcAction::Flee;
        choice.destination = VillageRetreatPoint(npc, false);
        choice.allowed = true;
        if (!Start(npc, choice))
        {
            return false;
        }
        run.tactical = true;
        run.phase = NpcPhase::Approach;
        run.phaseUntil = m_Time;
        run.timeBudget =
            JourneyBudget(npc.WorldPosition(), run.destination, npc.MoveSpeed() * 1.4f);
        npc.supportCall = {};
        npc.heroCast = VillageHeroSkill::None;
        npc.lastResult =
            returning ? "소속 마을로 토벌 원정 귀환 중" : "지원받기 위해 소속 마을로 대피";
    }
    if (threat.closest)
    {
        run.target = threat.closest->entity;
    }
    const auto origin = npc.WorldPosition();
    const bool atRefuge =
        VillageAt(origin) == int(npc.profile.village) && InsideSanctuary(origin.x, origin.y);
    const bool timedOut =
        m_Time >= run.startedAt + run.timeBudget || (returning && m_Time >= mission.deadline);
    if (atRefuge || timedOut)
    {
        if (atRefuge && run.target)
        {
            CallForSupport(npc, run.target, 1, true);
        }
        if (returning)
        {
            mission = {};
            RecordWorldEvent(atRefuge ? "expedition_return" : "expedition_failed",
                             npc.profile.name + (atRefuge ? " · 토벌 원정 귀환" : " · 귀환로 차단"),
                             origin,
                             &npc);
        }
        Finish(npc, atRefuge, atRefuge ? "소속 마을 성소에 도착" : "대피 경로를 확보하지 못했다");
        run = {};
        npc.cooldown[size_t(NpcAction::Flee)] = m_Time + 8;
        npc.mode = NpcMode::Daily;
        return true;
    }
    npc.mode = returning && !run.target ? NpcMode::Daily : NpcMode::Evacuate;
    if (m_Time >= run.phaseUntil && Travel(npc, run.destination, dt) == TravelResult::Unreachable)
    {
        run.destination = VillageRetreatPoint(npc, true);
        m_Game.CancelRoute(npc.Id());
        npc.path.clear();
        npc.pathIndex = 0;
        npc.nextPath = 0;
        run.phaseUntil = m_Time + 1;
    }
    return true;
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
    const auto* priority = threat.villageThreat ? threat.villageThreat : threat.objective;
    const auto* targetMemory = priority ? priority : threat.closest;
    const bool attacking = run.action == NpcAction::Attack || run.action == NpcAction::Raid;
    const auto canEngage = [&](NpcEntity target)
    {
        const auto failed = npc.failedUntil.find({NpcAction::Attack, target});
        return (failed == npc.failedUntil.end() || m_Time >= failed->second) && Visible(npc, target);
    };
    const bool switchTarget = active && attacking && priority && run.target != targetMemory->entity
                              && (run.phase == NpcPhase::Prepare || run.phase == NpcPhase::Approach)
                              && (threat.villageThreat || canEngage(targetMemory->entity));
    if (active
        && ((attacking && !switchTarget && (Alive(run.target) || run.phase == NpcPhase::Recover))
            || run.action == NpcAction::Bless || run.action == NpcAction::Heal))
    {
        Execute(npc, dt);
        return true;
    }

    bool canAttack = targetMemory && canEngage(targetMemory->entity);
    if (!canAttack && !threat.villageThreat && threat.objective && threat.closest
        && threat.closest != threat.objective)
    {
        targetMemory = threat.closest;
        canAttack = canEngage(targetMemory->entity);
    }
    const auto searchPoint = targetMemory ? targetMemory->position : npc.supportCall.position;
    const bool samePlan =
        active && run.tactical && !canAttack
        && (run.action == NpcAction::Patrol || run.action == NpcAction::Guard)
        && Length(run.destination.x - searchPoint.x, run.destination.y - searchPoint.y) < 1;
    if (samePlan)
    {
        Execute(npc, dt);
        if (helping && !targetMemory && run.phase == NpcPhase::Complete
            && (run.action == NpcAction::Guard || !run.applied))
        {
            npc.supportCall = {};
            npc.nextSense = m_Time;
        }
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
    choice.action = targetMemory ? NpcAction::Attack : NpcAction::Patrol;
    choice.allowed = true;
    choice.base = choice.weight = 100;
    choice.probability = 1;
    if (targetMemory)
    {
        choice.target = targetMemory->entity;
        choice.destination = targetMemory->position;
        choice.reason = threat.villageThreat ? "영웅이 소속 마을 인근의 적을 우선 공격"
                        : helping            ? "아군 지원 요청에 응해 적과 교전"
                                             : "관측한 적에게 직업별 무기로 대응";
        if (!canAttack)
        {
            // Path around the last sighting without attacking a target behind cover.
            choice.target = NoNpcEntity;
            choice.action = NpcAction::Patrol;
            choice.reason = threat.villageThreat ? "영웅이 마을 인근 적의 접근을 차단"
                                                 : "시야를 되찾기 위해 마지막 관측 지점으로 이동";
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
