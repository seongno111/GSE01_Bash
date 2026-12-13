#include "stdafx.h"
#include "NpcWorld.h"
#include "Prototype.h"
#include "Outposts.h"
#include "GameRules.h"
#include "LevelScaling.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>

using namespace GameRules;

namespace
{
    constexpr int BossHuntInitialLimit = 8;
    constexpr int BossHuntReinforcementSize = 4;
    constexpr int BossHuntActiveLimit = 16;
    constexpr double BossHuntReinforcementInterval = 60;
    constexpr float BossHuntMinHealth = .8f;
    constexpr float BossHuntMinMorale = .45f;
    constexpr float BossHuntMaxFatigue = .55f;
    constexpr float BossHuntHeroMaxFatigue = .75f;

    WorldPoint OutpostSlotHome(WorldPoint center, int slot)
    {
        const int location = (slot * 7) % OutpostCapacity;
        return {center.x + (location % 6 - 2.5) * 3, center.y + (location / 6 - 2.5) * 3};
    }
} // namespace

void NpcWorld::InitializeOutposts()
{
    m_Outposts.resize(Outposts.size());
    for (size_t index = 0; index < Outposts.size(); ++index)
    {
        auto& camp = m_Outposts[index];
        camp.nextSpawn = 12 + index * 2;
        camp.nextExpansion = 40 + index * 3;
        camp.radius = OutpostInitialPatrolRadius;
        EnsureOutpostBoss(index);
        for (int slot = 1; slot < OutpostCapacity; ++slot)
        {
            auto home = OutpostSlotHome(Outposts[index].center, slot);
            if (!m_Game.FindMonsterSpawn(home, home))
            {
                std::cerr << "[Monster] skipped blocked outpost slot=" << slot << " camp=" << index
                          << '\n';
                continue;
            }
            auto& enemy = m_Game.SpawnEnemy(OutpostMonster(index, slot));
            enemy.homeX = home.x;
            enemy.homeY = home.y;
            enemy.SetWorldPosition(enemy.homeX, enemy.homeY);
            enemy.outpost = int(index);
            enemy.ApplyLevelScaling(m_Game.Player().level);
            enemy.alive = slot < OutpostInitialPopulation;
            camp.spawned += enemy.alive ? 1 : 0;
            enemy.SetEnabled(enemy.alive);
            enemy.nextTargetScan = index * .03 + slot * .07;
            camp.members.push_back(enemy.Id());
            m_Enemies.push_back(enemy.Id());
        }
        EnsureOutpostBoss(index);
        RecordWorldEvent("outpost",
                         std::string(Outposts[index].name) + " 형성: 초기 병력 "
                             + std::to_string(camp.spawned) + " / 정원 "
                             + std::to_string(OutpostCapacity),
                         Outposts[index].center);
    }
}

EnemyActor* NpcWorld::EnsureOutpostBoss(size_t index)
{
    auto& camp = m_Outposts[index];
    if (auto* existing = static_cast<EnemyActor*>(m_Game.Scene().Find(camp.boss)))
    {
        return existing;
    }
    const MonsterKind kind = OutpostBossKind(index);
    const auto center = Outposts[index].center;
    EnemyActor* replacement = nullptr;
    double best = 1e9;
    for (auto id : camp.members)
    {
        auto* enemy = static_cast<EnemyActor*>(m_Game.Scene().Find(id));
        if (!enemy)
        {
            continue;
        }
        if (enemy->kind == kind)
        {
            camp.boss = id;
            return enemy;
        }
        const double distance = Length(enemy->homeX - center.x, enemy->homeY - center.y);
        if (!enemy->Definition().boss && distance < best)
        {
            replacement = enemy;
            best = distance;
        }
    }
    // Upgrade an existing roster slot on older saves, keeping the actor ID and roster capacity.
    if (replacement)
    {
        const bool addedToPopulation = !replacement->alive;
        replacement->PromoteOutpostBoss(kind);
        replacement->SetWorldPosition(replacement->homeX, replacement->homeY);
        camp.boss = replacement->Id();
        camp.spawned += addedToPopulation ? 1 : 0;
        return replacement;
    }
    WorldPoint home;
    if (!m_Game.FindMonsterSpawn(center, home))
    {
        return nullptr;
    }
    auto& boss = m_Game.SpawnEnemy(kind);
    boss.outpost = int(index);
    boss.homeX = home.x;
    boss.homeY = home.y;
    boss.patrolRadius = camp.radius;
    boss.SetWorldPosition(home.x, home.y);
    boss.ApplyLevelScaling(m_Game.Player().level);
    camp.boss = boss.Id();
    camp.members.push_back(boss.Id());
    m_Enemies.push_back(boss.Id());
    ++camp.spawned;
    return &boss;
}

void NpcWorld::RestoreOutpostBosses()
{
    bool legacy = true;
    for (size_t index = 0; index < m_Outposts.size(); ++index)
    {
        if (OutpostBossKind(index) == MonsterKind::HighDemon)
        {
            continue;
        }
        for (ActorId id : m_Outposts[index].members)
        {
            const auto* enemy = static_cast<const EnemyActor*>(m_Game.Scene().Find(id));
            if (enemy && enemy->kind == OutpostBossKind(index))
            {
                legacy = false;
            }
        }
    }
    for (size_t index = 0; index < m_Outposts.size(); ++index)
    {
        auto* boss = EnsureOutpostBoss(index);
        if (legacy && boss && !boss->alive)
        {
            boss->respawn = (std::max)(boss->respawn, OutpostBossRespawn);
            OnEnemyDefeated(*boss);
        }
    }
}

int NpcWorld::OutpostPopulation(size_t index) const
{
    int alive = 0;
    for (ActorId id : m_Outposts[index].members)
    {
        const auto* enemy = static_cast<const EnemyActor*>(m_Game.Scene().Find(id));
        alive += enemy && enemy->alive && enemy->EnabledInHierarchy() ? 1 : 0;
    }
    return alive;
}

bool NpcWorld::CanMusterBossHunt(const NpcActor& npc) const
{
    return npc.vitals.alive && npc.EnabledInHierarchy() && !npc.IsStunned() && !npc.vitals.frenzy
           && npc.mode == NpcMode::Daily && npc.mission.type == VillageMission::None
           && npc.heroCast == VillageHeroSkill::None
           && !(npc.execution.tactical && npc.execution.action == NpcAction::Flee
                && npc.execution.phase != NpcPhase::Complete)
           && (!npc.execution.playerRequest || npc.execution.phase == NpcPhase::Complete);
}

bool NpcWorld::CanJoinBossHunt(const NpcActor& npc) const
{
    return CanMusterBossHunt(npc) && npc.heroJourney < 0
           && VillageAt(npc.WorldPosition()) == int(npc.profile.village)
           && npc.vitals.health >= npc.vitals.maxHealth * BossHuntMinHealth
           && npc.vitals.morale >= BossHuntMinMorale
           && npc.vitals.fatigue <= (npc.HeroTitle() ? BossHuntHeroMaxFatigue : BossHuntMaxFatigue);
}

std::vector<NpcActor*>
NpcWorld::BossHuntVolunteers(size_t village, int maximum, int reserved, bool includeRecovering)
{
    std::vector<NpcActor*> fighters;
    NpcActor* priest = nullptr;
    int residents = 0;
    int away = 0;
    for (ActorId id : m_Actors)
    {
        auto* member = static_cast<NpcActor*>(m_Game.Scene().Find(id));
        if (!member || member->profile.village != village || !member->vitals.alive)
        {
            continue;
        }
        ++residents;
        away += member->mission.type != VillageMission::None ? 1 : 0;
        const bool ready = CanJoinBossHunt(*member);
        if (member->HeroTitle()
            || (!ready
                && (!includeRecovering || !CanMusterBossHunt(*member)
                    || VillageAt(member->WorldPosition()) != int(village))))
        {
            continue;
        }
        fighters.push_back(member);
        if (ready && member->profile.role == NpcRole::Priest)
        {
            if (!priest || member->vitals.holyPower > priest->vitals.holyPower)
            {
                priest = member;
            }
        }
    }
    const int count = (std::min)({maximum, residents / 2 - away - reserved, int(fighters.size())});
    if (count <= 0)
    {
        return {};
    }
    std::stable_sort(fighters.begin(),
                     fighters.end(),
                     [&](const auto* a, const auto* b)
                     {
                         if (includeRecovering)
                         {
                             const bool readyA = CanJoinBossHunt(*a);
                             const bool readyB = CanJoinBossHunt(*b);
                             if (readyA != readyB)
                             {
                                 return readyA;
                             }
                         }
                         return a->vitals.strength + a->vitals.armor * .25f
                                > b->vitals.strength + b->vitals.armor * .25f;
                     });
    fighters.resize(size_t(count));
    if (priest
        && std::none_of(fighters.begin(),
                        fighters.end(),
                        [](const auto* member)
                        {
                            return member->profile.role == NpcRole::Priest;
                        }))
    {
        fighters.back() = priest;
    }
    return fighters;
}

bool NpcWorld::UpdateBossHuntMuster(NpcActor& npc, float dt)
{
    if (m_Time >= npc.bossHuntMusterUntil || !CanMusterBossHunt(npc)
        || m_Societies[npc.profile.village].underAttack)
    {
        return false;
    }
    if (npc.heroJourney >= 0)
    {
        npc.heroJourney = -1;
        npc.heroJourneyTarget = NoNpcEntity;
        npc.heroReturning = false;
        npc.heroNextRouteRetry = m_Time + 15;
        ResetNpcAction(npc);
    }

    const auto origin = npc.WorldPosition();
    auto& run = npc.execution;
    if (VillageAt(origin) != int(npc.profile.village))
    {
        if (run.phase != NpcPhase::Complete)
        {
            ResetNpcAction(npc);
        }
        npc.lastResult = "토벌 원정 집결을 위해 소속 마을로 복귀";
        if (m_Time >= npc.nextDecision
            && Travel(npc, VillageRetreatPoint(npc, false), dt) == TravelResult::Unreachable)
        {
            npc.nextDecision = m_Time + 1.5;
        }
        return true;
    }
    if (run.phase != NpcPhase::Complete
        && (run.action == NpcAction::Rest || run.action == NpcAction::Reflect)
        && Length(run.destination.x - origin.x, run.destination.y - origin.y) < .85)
    {
        Execute(npc, dt);
        return true;
    }
    if (run.phase != NpcPhase::Complete)
    {
        ResetNpcAction(npc);
    }
    if (CanJoinBossHunt(npc))
    {
        npc.lastResult = "토벌 원정 집결 대기";
        return true;
    }

    const auto& vitals = npc.vitals;
    const bool needsRest =
        vitals.health < vitals.maxHealth * BossHuntMinHealth
        || vitals.fatigue > (npc.HeroTitle() ? BossHuntHeroMaxFatigue : BossHuntMaxFatigue);
    const NpcAction action = needsRest ? NpcAction::Rest : NpcAction::Reflect;
    if (m_Time >= npc.cooldown[size_t(action)])
    {
        NpcCandidate recovery;
        recovery.action = action;
        recovery.destination = origin;
        recovery.allowed = true;
        Start(npc, recovery);
    }
    return true;
}

void NpcWorld::AssignBossHunt(NpcActor& npc, size_t target, int survivorLimit, double deadline)
{
    ResetNpcAction(npc);
    npc.bossHuntMusterUntil = 0;
    npc.mission = {};
    npc.mission.type = VillageMission::BossHunt;
    npc.mission.destination = target;
    npc.mission.survivorLimit = survivorLimit;
    npc.mission.deadline = deadline;
    npc.lastResult = std::string(Outposts[target].name) + " 토벌 원정";
}

bool NpcWorld::DispatchBossHunt(size_t village, int residents)
{
    auto& society = m_Societies[village];
    auto* hero = Npc(m_Heroes[village].holder);
    if (residents < 12)
    {
        society.bossHuntStatus = "마을 인원 부족";
        return false;
    }
    if (!hero || !hero->vitals.alive || hero->heroVillage != int(village)
        || hero->profile.village != village)
    {
        society.bossHuntStatus = "영웅 계승 대기";
        return false;
    }
    std::array<bool, Outposts.size()> occupied{};
    for (ActorId id : m_Actors)
    {
        const auto* member = static_cast<const NpcActor*>(m_Game.Scene().Find(id));
        if (!member || !member->vitals.alive || !member->EnabledInHierarchy()
            || member->mission.type != VillageMission::BossHunt || member->mission.returning)
        {
            continue;
        }
        if (member->profile.village == village)
        {
            society.bossHuntStatus = "토벌 원정 중";
            return false;
        }
        occupied[member->mission.destination] = true;
    }
    size_t target = m_Outposts.size();
    double nearest = std::numeric_limits<double>::max();
    for (size_t i = 0; i < m_Outposts.size(); ++i)
    {
        const auto* boss = static_cast<const EnemyActor*>(m_Game.Scene().Find(m_Outposts[i].boss));
        if (occupied[i] || !boss || !boss->alive || !boss->EnabledInHierarchy())
        {
            continue;
        }
        const double distance = Length(Outposts[i].center.x - Villages[village].center.x,
                                       Outposts[i].center.y - Villages[village].center.y);
        if (distance < nearest)
        {
            nearest = distance;
            target = i;
        }
    }
    if (target == m_Outposts.size())
    {
        society.bossHuntStatus = "공격 가능한 거점 대기";
        return false;
    }
    if (hero->heroJourney >= 0 && hero->heroJourneyTarget != NoNpcEntity)
    {
        society.bossHuntStatus = "대사제 부활 지원 복귀 대기";
        return false;
    }
    auto fighters = BossHuntVolunteers(village, BossHuntInitialLimit - 1, 1);
    const bool heroReady = CanJoinBossHunt(*hero);
    if (!heroReady || fighters.size() < 4)
    {
        auto muster = BossHuntVolunteers(village, 4, 1, true);
        if (muster.size() < 4)
        {
            society.bossHuntStatus = "토벌 대원 모집 중";
            return false;
        }
        const double musterUntil = m_Time + 12;
        hero->bossHuntMusterUntil = musterUntil;
        for (auto* member : muster)
        {
            member->bossHuntMusterUntil = musterUntil;
        }
        society.bossHuntStatus = heroReady ? "토벌 대원 회복·집결 중" : "영웅 복귀·회복 대기";
        return false;
    }
    fighters.push_back(hero);
    const int initial = OutpostPopulation(target);
    const int survivorLimit = OutpostHuntSurvivorLimit(initial);
    const auto center = Outposts[target].center;
    auto& camp = m_Outposts[target];
    const auto* boss = static_cast<const EnemyActor*>(m_Game.Scene().Find(camp.boss));
    double budget = 0;
    for (const auto* member : fighters)
    {
        budget =
            (std::max)(budget, JourneyBudget(member->WorldPosition(), center, member->MoveSpeed()));
    }
    camp.forwardCamp = ForwardCampPoint(target, village);
    camp.campPlanned = true;
    camp.rallyUntil = 0;
    const double deadline = m_Time + budget + 190;
    for (auto* member : fighters)
    {
        AssignBossHunt(*member, target, survivorLimit, deadline);
    }
    camp.nextReinforcement = m_Time + BossHuntReinforcementInterval;
    camp.expeditionHeroDispatched = true;
    society.bossHuntStatus = "토벌 원정 중";
    RecordWorldEvent("boss_hunt_departure",
                     std::string(Villages[village].name) + " → " + Outposts[target].name + " · "
                         + std::to_string(fighters.size()) + "명 · 지휘 " + hero->HeroTitle()->title
                         + " " + hero->profile.name + " · " + boss->Definition().name + " 및 병력 "
                         + std::to_string(initial) + " → " + std::to_string(survivorLimit)
                         + "마리 이하",
                     Villages[village].center,
                     hero,
                     boss);
    return true;
}

void NpcWorld::UpdateBossHuntSupport(size_t target, const NpcActor& expedition, int activeMembers)
{
    auto& camp = m_Outposts[target];
    const auto village = expedition.profile.village;
    const auto& mission = expedition.mission;
    if (m_Time >= mission.deadline)
    {
        return;
    }
    if (camp.nextReinforcement == 0)
    {
        camp.nextReinforcement = m_Time + BossHuntReinforcementInterval;
    }
    if (!camp.expeditionHeroDispatched && activeMembers < BossHuntActiveLimit)
    {
        // Expeditions saved before the hero requirement can receive their commander on reload.
        auto* hero = Npc(m_Heroes[village].holder);
        if (hero && hero->heroVillage == int(village) && hero->profile.village == village
            && CanJoinBossHunt(*hero))
        {
            AssignBossHunt(*hero, target, mission.survivorLimit, mission.deadline);
            camp.expeditionHeroDispatched = true;
            ++activeMembers;
            RecordWorldEvent("boss_hunt_hero_joined",
                             std::string(hero->HeroTitle()->title) + " " + hero->profile.name
                                 + " · " + Outposts[target].name + " 원정에 합류",
                             hero->WorldPosition(),
                             hero);
        }
    }
    if (m_Time < camp.nextReinforcement || activeMembers >= BossHuntActiveLimit
        || m_Societies[village].underAttack)
    {
        return;
    }

    auto volunteers = BossHuntVolunteers(
        village,
        (std::min)(BossHuntReinforcementSize, BossHuntActiveLimit - activeMembers),
        0);
    const auto center = Outposts[target].center;
    const auto tooLate = [&](const NpcActor* member)
    {
        const double distance = Length(member->WorldX() - center.x, member->WorldY() - center.y);
        return m_Time + distance / member->MoveSpeed() >= mission.deadline;
    };
    volunteers.erase(std::remove_if(volunteers.begin(), volunteers.end(), tooLate),
                     volunteers.end());
    if (volunteers.empty())
    {
        camp.nextReinforcement = m_Time + 10;
        return;
    }
    for (auto* member : volunteers)
    {
        AssignBossHunt(*member, target, mission.survivorLimit, mission.deadline);
    }
    camp.nextReinforcement = m_Time + BossHuntReinforcementInterval;
    RecordWorldEvent("boss_hunt_reinforcement",
                     std::string(Villages[village].name) + " → " + Outposts[target].name
                         + " · 지원군 " + std::to_string(volunteers.size()) + "명 출발",
                     Villages[village].center,
                     volunteers.front());
}

WorldPoint NpcWorld::ForwardCampPoint(size_t target, size_t village) const
{
    const auto center = Outposts[target].center;
    const auto home = Villages[village].center;
    const double direction = std::atan2(home.y - center.y, home.x - center.x);
    for (int radius = 24; radius <= 32; ++radius)
    {
        for (int i = 0; i <= 24; ++i)
        {
            const double angle = direction + (i % 2 ? 1 : -1) * ((i + 1) / 2) * .08;
            const WorldPoint point{center.x + radius * std::cos(angle),
                                   center.y + radius * std::sin(angle)};
            if (Walkable(point.x, point.y) && Walkable(point.x + 1, point.y)
                && Walkable(point.x - 1, point.y) && Walkable(point.x, point.y + 1)
                && Walkable(point.x, point.y - 1))
            {
                return point;
            }
        }
    }
    return {center.x + 24 * std::cos(direction), center.y + 24 * std::sin(direction)};
}

void NpcWorld::EstablishForwardCamp(NpcActor& npc)
{
    const auto target = npc.mission.destination;
    auto& camp = m_Outposts[target];
    if (camp.rallyUntil == 0)
    {
        camp.rallyUntil = m_Time + 10;
        RecordWorldEvent("boss_hunt_camp",
                         std::string(Villages[npc.profile.village].name) + " · "
                             + Outposts[target].name + " 인근 전선기지 구축",
                         camp.forwardCamp,
                         &npc);
    }
    npc.mission.serviceUntil = (std::max)(camp.rallyUntil, m_Time + 2);
    npc.mission.pathFailures = 0;
}

bool NpcWorld::UpdateBossHunt(NpcActor& npc, float dt)
{
    auto& mission = npc.mission;
    auto& camp = m_Outposts[mission.destination];
    if (!mission.returning && !camp.campPlanned)
    {
        camp.forwardCamp = ForwardCampPoint(mission.destination, npc.profile.village);
        camp.campPlanned = true;
    }
    const auto& site = Outposts[mission.destination];
    const auto* boss = static_cast<const EnemyActor*>(m_Game.Scene().Find(camp.boss));
    const auto returnHome = [&](NpcActor& member, const char* reason)
    {
        ResetNpcAction(member);
        member.heroCast = VillageHeroSkill::None;
        member.mission.returning = true;
        member.mission.regrouping = false;
        member.mission.pathFailures = 0;
        member.mission.nextService = 0;
        member.mission.deadline = m_Time
                                  + JourneyBudget(member.WorldPosition(),
                                                  Villages[member.profile.village].center,
                                                  member.MoveSpeed() * 1.4f);
        member.lastResult = reason;
    };
    if (!mission.returning && boss && !boss->alive)
    {
        const int survivors = OutpostPopulation(mission.destination);
        if (survivors <= mission.survivorLimit)
        {
            RecordWorldEvent("boss_hunt_complete",
                             std::string(site.name) + " · 보스 사살 및 생존 개체 "
                                 + std::to_string(survivors) + "마리로 감소",
                             npc.WorldPosition(),
                             &npc,
                             boss);
            for (ActorId id : m_Actors)
            {
                auto* member = static_cast<NpcActor*>(m_Game.Scene().Find(id));
                if (member && member->vitals.alive && member->profile.village == npc.profile.village
                    && member->mission.type == VillageMission::BossHunt
                    && !member->mission.returning
                    && member->mission.destination == mission.destination)
                {
                    returnHome(*member, "거점 토벌 완료, 귀환 중");
                    member->GainExperience(NpcRules::ExpeditionExperience);
                }
            }
        }
    }
    if (!mission.returning
        && (m_Time >= mission.deadline || mission.pathFailures >= 4 || npc.vitals.frenzy))
    {
        returnHome(npc, "거점 토벌 중단, 귀환 중");
        RecordWorldEvent("expedition_failed",
                         npc.profile.name + " · " + npc.lastResult,
                         npc.WorldPosition(),
                         &npc);
    }
    if (mission.returning || npc.mode != NpcMode::Daily
        || npc.execution.phase != NpcPhase::Complete)
    {
        return false;
    }
    if (m_Time < mission.nextService)
    {
        return true;
    }
    if (mission.serviceUntil == 0
        && Length(npc.WorldX() - camp.forwardCamp.x, npc.WorldY() - camp.forwardCamp.y) <= 2)
    {
        ResetNpcAction(npc);
        EstablishForwardCamp(npc);
        npc.lastResult = "전선기지에서 원정대 집결 중";
    }
    if (m_Time < mission.serviceUntil)
    {
        return true;
    }
    if (mission.serviceUntil > 0 && !mission.arrived
        && Length(npc.WorldX() - site.center.x, npc.WorldY() - site.center.y)
               <= OutpostGarrisonRadius)
    {
        mission.arrived = true;
    }
    // Approach the known command post. Once there, search surviving garrison positions.
    WorldPoint goal = boss ? WorldPoint{boss->homeX, boss->homeY} : site.center;
    if (mission.serviceUntil == 0)
    {
        goal = camp.forwardCamp;
    }
    else if (mission.arrived)
    {
        const EnemyActor* chosen = boss && boss->alive ? boss : nullptr;
        if (!chosen)
        {
            double nearest = std::numeric_limits<double>::max();
            for (ActorId id : camp.members)
            {
                const auto* enemy = static_cast<const EnemyActor*>(m_Game.Scene().Find(id));
                if (!enemy || !enemy->alive || !enemy->EnabledInHierarchy())
                {
                    continue;
                }
                const double distance =
                    Length(npc.WorldX() - enemy->WorldX(), npc.WorldY() - enemy->WorldY());
                if (distance < nearest)
                {
                    nearest = distance;
                    chosen = enemy;
                }
            }
        }
        if (chosen)
        {
            goal = chosen->WorldPosition();
        }
    }
    if (Length(npc.WorldX() - goal.x, npc.WorldY() - goal.y) < .7)
    {
        npc.nextSense = m_Time;
        mission.nextService = m_Time + .5;
        return true;
    }
    const auto travel = Travel(npc, goal, dt);
    if (travel == TravelResult::Unreachable)
    {
        ++mission.pathFailures;
        mission.nextService = m_Time + 1.5;
        npc.nextPath = 0;
    }
    else if (travel == TravelResult::Moving)
    {
        mission.pathFailures = 0;
    }
    return true;
}

void NpcWorld::OnEnemyDefeated(const EnemyActor& enemy)
{
    if (enemy.outpost < 0 || size_t(enemy.outpost) >= m_Outposts.size())
    {
        return;
    }
    const size_t index = size_t(enemy.outpost);
    auto& camp = m_Outposts[index];
    if (enemy.Id() != camp.boss)
    {
        return;
    }
    const float previous = camp.radius;
    camp.radius = (std::max)(OutpostSuppressedRadius, previous * OutpostRadiusRetention);
    camp.nextExpansion = m_Time + OutpostBossRespawn + 40;
    camp.nextWave = (std::max)(camp.nextWave, m_Time + OutpostBossRespawn);
    for (ActorId id : camp.members)
    {
        if (auto* member = static_cast<EnemyActor*>(m_Game.Scene().Find(id)))
        {
            member->patrolRadius = camp.radius;
            if (member->alive)
            {
                member->returningHome = member->raidVillage >= 0
                                        || Length(member->WorldX() - Outposts[index].center.x,
                                                  member->WorldY() - Outposts[index].center.y)
                                               > camp.radius;
                member->raidVillage = -1;
                m_Game.CancelRoute(id);
                member->route.clear();
                member->nextRoute = 0;
            }
        }
    }
    RecordWorldEvent("outpost_boss_down",
                     std::string(Outposts[index].name) + " · " + enemy.Definition().name
                         + " 사망 · 순찰 " + std::to_string(int(previous)) + " → "
                         + std::to_string(int(camp.radius)) + "칸",
                     enemy.WorldPosition(),
                     &enemy);
}

void NpcWorld::RespawnOutpostMember(EnemyActor& enemy, WorldPoint home)
{
    auto& camp = m_Outposts[size_t(enemy.outpost)];
    enemy.homeX = home.x;
    enemy.homeY = home.y;
    enemy.SetWorldPosition(home.x, home.y);
    enemy.ResetAnimation();
    enemy.ResetCombat();
    enemy.health = enemy.maxHealth;
    enemy.respawn = 0;
    enemy.alive = true;
    enemy.SetEnabled(true);
    enemy.raidVillage = -1;
    enemy.patrolRadius = camp.radius;
    ++camp.spawned;
}

void NpcWorld::RefillOutpostOnBossReturn(size_t index, EnemyActor& boss)
{
    struct Spawn
    {
        EnemyActor* member;
        WorldPoint home;
        MonsterKind kind;
    };

    auto& camp = m_Outposts[index];
    const auto center = Outposts[index].center;
    std::vector<Spawn> pending;
    std::vector<WorldPoint> occupied;
    for (ActorId id : camp.members)
    {
        auto* member = static_cast<EnemyActor*>(m_Game.Scene().Find(id));
        if (!member)
        {
            return;
        }
        const WorldPoint home{member->homeX, member->homeY};
        if (member->alive && member->EnabledInHierarchy())
        {
            occupied.push_back(home);
            occupied.push_back(member->WorldPosition());
        }
        else
        {
            pending.push_back({member, home, member->kind});
        }
    }

    // Older worlds may have fewer slots if the original terrain blocked a spawn.
    for (int slot = int(camp.members.size()); slot < OutpostCapacity; ++slot)
    {
        pending.push_back({nullptr, OutpostSlotHome(center, slot), OutpostMonster(index, slot)});
    }
    const auto available = [&](WorldPoint point)
    {
        if (std::abs(point.x - center.x) >= OutpostHalfExtent
            || std::abs(point.y - center.y) >= OutpostHalfExtent
            || InsideSanctuary(point.x, point.y) || !Walkable(point.x, point.y))
        {
            return false;
        }
        return std::none_of(occupied.begin(),
                            occupied.end(),
                            [&](WorldPoint other)
                            {
                                return Length(point.x - other.x, point.y - other.y) < 1.1;
                            });
    };
    // Reserve every position before reviving the boss. A blocked camp can retry as a group.
    for (auto& spawn : pending)
    {
        if (!available(spawn.home))
        {
            const auto preferred = spawn.home;
            double best = std::numeric_limits<double>::infinity();
            for (int y = 1 - OutpostHalfExtent; y < OutpostHalfExtent; ++y)
            {
                for (int x = 1 - OutpostHalfExtent; x < OutpostHalfExtent; ++x)
                {
                    const WorldPoint point{center.x + x, center.y + y};
                    const double distance = Length(point.x - preferred.x, point.y - preferred.y);
                    if (distance < best && available(point))
                    {
                        best = distance;
                        spawn.home = point;
                    }
                }
            }
            if (!std::isfinite(best))
            {
                return;
            }
        }
        occupied.push_back(spawn.home);
    }

    for (auto& spawn : pending)
    {
        if (!spawn.member)
        {
            spawn.member = &m_Game.SpawnEnemy(spawn.kind);
            spawn.member->outpost = int(index);
            camp.members.push_back(spawn.member->Id());
            m_Enemies.push_back(spawn.member->Id());
        }
        RespawnOutpostMember(*spawn.member, spawn.home);
        spawn.member->ApplyLevelScaling(m_Game.Player().level);
    }

    camp.nextExpansion = m_Time + 40;
    RecordWorldEvent("outpost_boss_return",
                     std::string(Outposts[index].name) + " · 보스 포함 "
                         + std::to_string(pending.size()) + "마리 부활 · 병력 "
                         + std::to_string(OutpostPopulation(index)) + "/"
                         + std::to_string(OutpostCapacity),
                     center,
                     &boss);
}

void NpcWorld::UpdateOutposts()
{
    std::array<const NpcActor*, Outposts.size()> expeditions{};
    std::array<int, Outposts.size()> activeMembers{};
    for (ActorId id : m_Actors)
    {
        const auto* member = static_cast<const NpcActor*>(m_Game.Scene().Find(id));
        if (!member || !member->vitals.alive || !member->EnabledInHierarchy()
            || member->mission.type != VillageMission::BossHunt || member->mission.returning)
        {
            continue;
        }
        const auto target = member->mission.destination;
        ++activeMembers[target];
        if (!expeditions[target]
            || member->mission.deadline > expeditions[target]->mission.deadline)
        {
            expeditions[target] = member;
        }
    }
    for (size_t index = 0; index < m_Outposts.size(); ++index)
    {
        auto& camp = m_Outposts[index];
        const auto center = Outposts[index].center;
        const auto* expedition = expeditions[index];
        if (expedition)
        {
            UpdateBossHuntSupport(index, *expedition, activeMembers[index]);
        }
        else
        {
            camp.nextReinforcement = 0;
            camp.expeditionHeroDispatched = false;
            camp.campPlanned = false;
            camp.rallyUntil = 0;
        }
        auto* boss = expedition ? static_cast<EnemyActor*>(m_Game.Scene().Find(camp.boss))
                                : EnsureOutpostBoss(index);
        const bool commanded = boss && boss->alive;
        if (commanded && m_Time >= camp.nextExpansion)
        {
            camp.nextExpansion = m_Time + 40;
            if (camp.radius < OutpostMaximumPatrolRadius)
            {
                camp.radius = (std::min)(OutpostMaximumPatrolRadius, camp.radius + 4);
                RecordWorldEvent("outpost_expansion",
                                 std::string(Outposts[index].name)
                                     + " 순찰·습격 반경 확대: " + std::to_string(int(camp.radius)),
                                 center);
            }
        }
        std::vector<EnemyActor*> garrison;
        EnemyActor* vacant = nullptr;
        for (auto id : camp.members)
        {
            auto* enemy = dynamic_cast<EnemyActor*>(m_Game.Scene().Find(id));
            if (!enemy)
            {
                continue;
            }
            enemy->patrolRadius = camp.radius;
            if (commanded && !enemy->Definition().boss && !enemy->alive && enemy->respawn <= 0
                && !vacant)
            {
                vacant = enemy;
            }
            if (enemy->alive && enemy->raidVillage < 0 && !enemy->returningHome
                && Length(enemy->WorldX() - center.x, enemy->WorldY() - center.y)
                       < OutpostGarrisonRadius)
            {
                garrison.push_back(enemy);
            }
        }
        if (!expedition && m_Time >= camp.nextSpawn)
        {
            camp.nextSpawn = m_Time + OutpostSpawnInterval;
            if (!commanded && boss && boss->respawn <= 0)
            {
                RefillOutpostOnBossReturn(index, *boss);
            }
            else if (vacant && Walkable(vacant->homeX, vacant->homeY))
            {
                RespawnOutpostMember(*vacant, {vacant->homeX, vacant->homeY});
                garrison.push_back(vacant);
                RecordWorldEvent("outpost_spawn",
                                 std::string(Outposts[index].name) + " 병력 증원",
                                 center,
                                 vacant);
            }
        }
        if (!commanded || garrison.size() < OutpostWaveThreshold || m_Time < camp.nextWave)
        {
            continue;
        }
        int target = -1;
        double nearest = 1e9;
        for (size_t village = 0; village < Villages.size(); ++village)
        {
            bool inhabited = false;
            for (auto id : m_Actors)
            {
                const auto* npc = dynamic_cast<const NpcActor*>(m_Game.Scene().Find(id));
                if (npc && npc->vitals.alive && npc->profile.village == village)
                {
                    inhabited = true;
                    break;
                }
            }
            const auto destination = Villages[village].center;
            const double distance = Length(destination.x - center.x, destination.y - center.y);
            if (inhabited && distance < nearest)
            {
                target = int(village);
                nearest = distance;
            }
        }
        if (target < 0)
        {
            continue;
        }
        std::vector<EnemyActor*> raiders;
        for (auto* enemy : garrison)
        {
            if (!enemy->Definition().boss)
            {
                raiders.push_back(enemy);
            }
        }
        if (raiders.size() < OutpostWaveSize)
        {
            continue;
        }
        for (int member = 0; member < OutpostWaveSize; ++member)
        {
            auto& enemy = *raiders[member];
            enemy.raidVillage = target;
            enemy.returningHome = false;
            enemy.raidUntil = m_Time
                              + JourneyBudget(enemy.WorldPosition(),
                                              Villages[size_t(target)].center,
                                              enemy.speed);
            m_Game.CancelRoute(enemy.Id());
            enemy.route.clear();
            enemy.nextRoute = 0;
        }
        ++camp.waves;
        camp.nextWave = m_Time + 80;
        RecordWorldEvent("monster_wave",
                         std::string(Outposts[index].name) + " → " + Villages[target].name
                             + " 집단 습격: " + std::to_string(OutpostWaveSize) + "마리 / 웨이브 "
                             + std::to_string(camp.waves),
                         center,
                         raiders.front());
    }
}

bool NpcWorld::UpdateOutpostEnemy(EnemyActor& enemy, float dt)
{
    if (enemy.outpost < 0)
    {
        return false;
    }
    if (!enemy.alive)
    {
        enemy.respawn = (std::max)(0.0f, enemy.respawn - dt);
        enemy.raidVillage = -1;
        enemy.returningHome = false;
        return true;
    }
    if (enemy.IsStunned())
    {
        return true;
    }
    if (enemy.raidVillage >= 0
        && (m_Time >= enemy.raidUntil || enemy.health < enemy.maxHealth * .2f))
    {
        RecordWorldEvent("wave_retreat",
                         "습격 몬스터가 거점으로 철수한다",
                         enemy.WorldPosition(),
                         &enemy);
        enemy.raidVillage = -1;
        enemy.returningHome = true;
        m_Game.CancelRoute(enemy.Id());
        enemy.route.clear();
        enemy.nextRoute = 0;
    }
    const size_t index = size_t(enemy.outpost);
    const auto center = Outposts[index].center;
    WorldPoint returnPoint{enemy.homeX, enemy.homeY};
    if (Length(returnPoint.x - center.x, returnPoint.y - center.y) > enemy.patrolRadius)
    {
        if (const auto* boss =
                static_cast<const EnemyActor*>(m_Game.Scene().Find(m_Outposts[index].boss)))
        {
            returnPoint = {boss->homeX, boss->homeY};
        }
    }
    if (enemy.returningHome
        && Length(enemy.WorldX() - returnPoint.x, enemy.WorldY() - returnPoint.y) < 1.2)
    {
        enemy.returningHome = false;
    }
    const bool beyondLeash =
        enemy.raidVillage < 0
        && Length(enemy.WorldX() - center.x, enemy.WorldY() - center.y)
               > (enemy.Definition().boss
                      ? (std::min)(enemy.Definition().leashRange, enemy.patrolRadius)
                      : enemy.patrolRadius)
                     + 2;
    if (beyondLeash && !enemy.returningHome)
    {
        enemy.returningHome = true;
        m_Game.CancelRoute(enemy.Id());
        enemy.route.clear();
        enemy.nextRoute = 0;
    }
    if (m_Time >= enemy.nextTargetScan && !enemy.CommittingAttack())
    {
        enemy.nextTargetScan = m_Time + .5;
        Actor* target = beyondLeash || enemy.returningHome ? nullptr : EnemyTarget(enemy);
        enemy.combatTarget = target ? target->Id() : InvalidActor;
    }
    Actor* target = m_Game.Scene().Find(enemy.combatTarget);
    const auto* npc = dynamic_cast<const NpcActor*>(target);
    if (target
        && (!target->EnabledInHierarchy() || (npc && !npc->vitals.alive)
            || InsideSanctuary(target->WorldX(), target->WorldY()) || beyondLeash
            || enemy.returningHome))
    {
        target = nullptr;
        enemy.combatTarget = InvalidActor;
    }
    const double distance =
        target ? Length(target->WorldX() - enemy.WorldX(), target->WorldY() - enemy.WorldY()) : 1e9;
    if (!target && enemy.raidVillage < 0
        && Length(enemy.WorldX() - enemy.homeX, enemy.WorldY() - enemy.homeY) < 3)
    {
        enemy.health =
            (std::min)(enemy.maxHealth,
                       enemy.health + dt * 2 * LevelScaling::ForLevel(enemy.scalingLevel).health);
    }
    if (enemy.UsesMonsterTactics())
    {
        if (enemy.UpdateMonsterTactics(dt, target, beyondLeash || enemy.returningHome))
        {
            return true;
        }
    }
    else
    {
        enemy.recovery = (std::max)(0.0f, enemy.recovery - dt);
    }
    if (enemy.attackWindup > 0)
    {
        enemy.attackWindup = (std::max)(0.0f, enemy.attackWindup - dt);
        if (enemy.attackWindup <= 0)
        {
            enemy.recovery = 1.2f;
            if (target && distance < 1.2
                && m_Game.ClearShot(enemy.WorldX(),
                                    enemy.WorldY(),
                                    target->WorldX(),
                                    target->WorldY()))
            {
                Damage(Entity(enemy), Entity(*target), enemy.damage);
            }
        }
        return true;
    }
    if (target && distance < .9 && enemy.recovery <= 0
        && m_Game.ClearShot(enemy.WorldX(), enemy.WorldY(), target->WorldX(), target->WorldY()))
    {
        enemy.attackWindup = .55f;
        enemy.BeginAttackAnimation(target->WorldX() - enemy.WorldX(),
                                   target->WorldY() - enemy.WorldY(),
                                   enemy.attackWindup + enemy.Definition().attackRecovery);
        return true;
    }
    WorldPoint destination = returnPoint;
    if (target)
    {
        destination = target->WorldPosition();
    }
    else if (enemy.raidVillage >= 0)
    {
        const auto town = Villages[size_t(enemy.raidVillage)].center;
        const double phase = double(enemy.Id() % 6) * 1.047197551;
        destination = {town.x - 4 + std::cos(phase) * 2, town.y + 4 + std::sin(phase) * 2};
    }
    else if (!beyondLeash && !enemy.returningHome)
    {
        const double phase =
            double(Hash(enemy.Id(), std::int64_t(m_Time / 12), m_Seed) % 6283) * .001;
        const double radius = !enemy.Definition().boss && enemy.Id() % 3 == 0
                                  ? enemy.patrolRadius
                                  : (std::min)(9.0, double(enemy.patrolRadius));
        const WorldPoint patrol{center.x + std::cos(phase) * radius,
                                center.y + std::sin(phase) * radius};
        if (Walkable(patrol.x, patrol.y) && !InsideSanctuary(patrol.x, patrol.y))
        {
            destination = patrol;
        }
    }
    if (enemy.recovery > 0
        || Length(destination.x - enemy.WorldX(), destination.y - enemy.WorldY())
               < (target ? .05 : .4))
    {
        return true;
    }
    const float travelSpeed = enemy.speed * (enemy.raidVillage >= 0 ? 1.25f : 1.0f);
    m_Game.MoveEnemy(enemy, destination.x, destination.y, travelSpeed, dt);
    return true;
}
