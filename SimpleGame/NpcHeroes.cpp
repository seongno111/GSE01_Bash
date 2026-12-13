#include "stdafx.h"
#include "NpcWorld.h"
#include "Prototype.h"

#include <algorithm>
#include <cmath>
#include <limits>

using namespace GameRules;

static_assert(VillageHeroCatalog.size() == Villages.size(), "Each village needs a hero title");

namespace
{
    enum class HeroDuty
    {
        Cathedral,
        Dawn,
        Iron,
        Market,
        Seekers,
        Outlaws
    };

    double DistanceBetween(WorldPoint a, WorldPoint b)
    {
        return Length(a.x - b.x, a.y - b.y);
    }

} // namespace

const char* HeroSkillName(VillageHeroSkill skill)
{
    switch (skill)
    {
    case VillageHeroSkill::Revive:
        return "재의 부활";
    case VillageHeroSkill::Heal:
        return "자비의 원";
    case VillageHeroSkill::Purify:
        return "새벽 정화";
    case VillageHeroSkill::Ward:
        return "철벽 결계";
    case VillageHeroSkill::Supplies:
        return "황금 구호대";
    case VillageHeroSkill::Hunt:
        return "잿길의 일격";
    case VillageHeroSkill::Ambush:
        return "검은 이빨 매복";
    default:
        return "";
    }
}

namespace
{
    double SkillCooldown(VillageHeroSkill skill)
    {
        switch (skill)
        {
        case VillageHeroSkill::Heal:
            return 9;
        case VillageHeroSkill::Purify:
            return 14;
        case VillageHeroSkill::Ward:
            return 16;
        case VillageHeroSkill::Supplies:
            return 45;
        case VillageHeroSkill::Hunt:
            return 8;
        case VillageHeroSkill::Ambush:
            return 12;
        default:
            return 0;
        }
    }
} // namespace

void NpcWorld::SucceedVillageHero(size_t village, const NpcActor* predecessor)
{
    auto& seat = m_Heroes[village];
    if (predecessor)
    {
        seat.previousHolder = predecessor->Entity();
    }
    seat.holder = NoNpcEntity;
    std::vector<NpcActor*> eligible;
    for (ActorId id : m_Actors)
    {
        auto* npc = static_cast<NpcActor*>(m_Game.Scene().Find(id));
        if (npc && npc->Entity() != seat.previousHolder && npc->profile.village == village
            && npc->vitals.alive && !npc->vitals.frenzy && npc->EnabledInHierarchy()
            && !npc->HeroTitle())
        {
            eligible.push_back(npc);
        }
    }
    if (eligible.empty())
    {
        return;
    }
    // Prefer the village's signature occupation for the first title holder only.
    NpcActor* chosen = nullptr;
    if (seat.generations == 0)
    {
        constexpr NpcRole founders[] = {NpcRole::Priest,
                                        NpcRole::Priest,
                                        NpcRole::Knight,
                                        NpcRole::Merchant,
                                        NpcRole::Adventurer,
                                        NpcRole::Raider};
        for (auto* npc : eligible)
        {
            if (npc->profile.role == founders[village])
            {
                chosen = npc;
                break;
            }
        }
    }
    if (!chosen)
    {
        chosen =
            eligible[Hash(village, seat.generations, m_Seed ^ 0x6e2f8539ULL) % eligible.size()];
    }
    seat.holder = chosen->Entity();
    ++seat.generations;
    chosen->SetHeroTitle(int(village));
    chosen->mission = {};
    ResetNpcAction(*chosen);
    chosen->lastResult = std::string(chosen->HeroTitle()->title) + " 칭호를 계승했다";
    RecordWorldEvent("hero_succession",
                     chosen->profile.name + " — " + chosen->lastResult,
                     chosen->WorldPosition(),
                     chosen,
                     Npc(seat.previousHolder));
}

void NpcWorld::RefreshVillageHeroes()
{
    for (size_t village = 0; village < m_Heroes.size(); ++village)
    {
        if (!m_Heroes[village].holder)
        {
            SucceedVillageHero(village);
        }
    }
}

bool NpcWorld::HeroFriendlyVillage(size_t home, size_t other) const
{
    return home == other
           || (m_Societies[home].relations[other] >= 10 && m_Societies[other].relations[home] >= 0);
}

bool NpcWorld::CanReviveWithHero(const NpcActor& hero, const NpcActor& patient) const
{
    if (patient.vitals.alive || !patient.EnabledInHierarchy())
    {
        return false;
    }
    const int location = VillageAt(patient.WorldPosition());
    const bool eligible = patient.IsMutated()
                          || (!patient.vitals.frenzy && !Hostile(hero, patient.Entity())
                              && !Hostile(patient, hero.Entity()));
    return eligible && HeroFriendlyVillage(hero.profile.village, patient.profile.village)
           && (location >= 0 ? HeroFriendlyVillage(hero.profile.village, size_t(location))
                             : DistanceBetween(hero.WorldPosition(), patient.WorldPosition()) <= 6);
}

void NpcWorld::DeferRevival(NpcActor& hero, const char* reason)
{
    auto* patient = Npc(hero.heroJourneyTarget);
    if (patient && !patient->vitals.alive)
    {
        patient->revivalRetryAt = m_Time + 180;
        RecordWorldEvent("revival_deferred",
                         hero.profile.name + " · " + patient->profile.name + " 부활 지원 보류 · " + reason,
                         hero.WorldPosition(),
                         &hero,
                         patient,
                         patient->vitals.revivalRequest);
    }
    ResetNpcAction(hero);
    hero.heroReturning = true;
    hero.heroJourneyDeadline = m_Time + JourneyBudget(hero.WorldPosition(), hero.home, hero.MoveSpeed());
    hero.heroNextRouteRetry = m_Time;
}

bool NpcWorld::ResolveHeroSkill(NpcActor& npc)
{
    const auto skill = npc.heroCast;
    const auto origin = npc.WorldPosition();
    const auto inRange = [&](const Actor& actor)
    {
        return DistanceBetween(origin, actor.WorldPosition()) <= npc.heroCastRadius
               && m_Game.ClearShot(origin.x, origin.y, actor.WorldX(), actor.WorldY());
    };
    Actor* affected = nullptr;
    int count = 0;
    auto& seat = m_Heroes[size_t(npc.heroVillage)];
    if (skill == VillageHeroSkill::Revive)
    {
        auto* patient = Npc(npc.heroTarget);
        if (!patient || !CanReviveWithHero(npc, *patient) || !inRange(*patient)
            || !Walkable(patient->WorldX(), patient->WorldY()))
        {
            return false;
        }
        ResetNpcAction(*patient);
        patient->mission = {};
        patient->ResetAnimation();
        const bool purified = patient->IsMutated();
        if (purified)
        {
            patient->vitals.corruption = 0;
            patient->vitals.frenzy = false;
            patient->knowledge.clear();
            patient->supportCall = {};
            RecordWorldEvent("mutant_purified",
                             patient->profile.name + " · 대사제의 정화 부활",
                             patient->WorldPosition(),
                             &npc,
                             patient);
        }
        patient->vitals.alive = true;
        patient->revivalRetryAt = 0;
        patient->vitals.revivalRequest = 0;
        patient->vitals.revivalDelivered = false;
        patient->vitals.health = patient->vitals.maxHealth * .55f;
        patient->vitals.morale = (std::max)(.55f, patient->vitals.morale);
        patient->vitals.fatigue = (std::min)(.45f, patient->vitals.fatigue);
        patient->heroWardUntil = m_Time + 5;
        patient->mode = NpcMode::Daily;
        patient->nextSense = m_Time;
        patient->lastResult = purified ? "대사제의 기도로 정화되어 되살아났다"
                                       : "대사제의 기도로 되살아났다";
        seat.reviveReadyAt = m_Time + 90;
        affected = patient;
        count = 1;
    }
    else if (skill == VillageHeroSkill::Hunt)
    {
        auto* target = dynamic_cast<EnemyActor*>(Resolve(npc.heroTarget));
        if (!target || !Alive(npc.heroTarget) || !inRange(*target)
            || InsideSanctuary(target->WorldX(), target->WorldY()))
        {
            return false;
        }
        Damage(npc.Entity(), npc.heroTarget, npc.vitals.strength * 2.1f);
        if (target->alive && !target->Definition().boss)
        {
            target->StunFor(.9f);
        }
        affected = target;
        count = 1;
    }
    else if (skill == VillageHeroSkill::Ambush)
    {
        auto* target = Npc(npc.heroTarget);
        if (!target || !Alive(npc.heroTarget) || !inRange(*target)
            || target->profile.village == npc.profile.village
            || HeroFriendlyVillage(npc.profile.village, target->profile.village)
            || InsideSanctuary(target->WorldX(), target->WorldY())
            || InsideSanctuary(origin.x, origin.y))
        {
            return false;
        }
        Damage(npc.Entity(), npc.heroTarget, npc.vitals.strength * 1.65f, true);
        if (target->vitals.alive)
        {
            target->StunFor(.65f);
        }
        affected = target;
        count = 1;
    }
    else
    {
        if (skill == VillageHeroSkill::Supplies && npc.heroJourney >= 0 && !npc.heroReturning
            && VillageAt(origin) == npc.heroJourney
            && HeroFriendlyVillage(npc.profile.village, size_t(npc.heroJourney)))
        {
            auto& source = m_Economies[npc.profile.village];
            auto& destination = m_Economies[size_t(npc.heroJourney)];
            const int food = std::clamp(source.food - 60, 0, 18);
            const int medicine = std::clamp(source.medicine - 25, 0, 6);
            source.food -= food;
            source.medicine -= medicine;
            destination.food += food;
            destination.medicine += medicine;
            count += food + medicine > 0 ? 1 : 0;
        }
        const auto aid = [&](NpcActor& ally)
        {
            if (!HealingAlly(npc, ally.Entity()) || !inRange(ally))
            {
                return;
            }
            bool helped = false;
            if (skill == VillageHeroSkill::Ward)
            {
                ally.heroWardUntil = (std::max)(ally.heroWardUntil, m_Time + 7);
                helped = true;
            }
            else
            {
                const float fraction = skill == VillageHeroSkill::Heal ? .33f : .18f;
                const float restored = (std::min)(ally.vitals.maxHealth - ally.vitals.health,
                                                  ally.vitals.maxHealth * fraction);
                if (restored > 0)
                {
                    ally.vitals.health += restored;
                    m_Game.AddCombatText(ally.WorldX(),
                                         ally.WorldY(),
                                         "+" + std::to_string(int(std::lround(restored))),
                                         Color(.6f, 1, .72f));
                    helped = true;
                }
            }
            if (skill == VillageHeroSkill::Purify && ally.vitals.corruption > 0
                && ally.vitals.corruption < MutationThreshold)
            {
                ally.vitals.corruption = (std::max)(0.0f, ally.vitals.corruption - 30);
                helped = true;
            }
            count += helped ? 1 : 0;
        };
        aid(npc);
        for (ActorId id : NearbyNpcs(origin, npc.heroCastRadius))
        {
            auto* ally = static_cast<NpcActor*>(m_Game.Scene().Find(id));
            if (ally && ally != &npc)
            {
                aid(*ally);
            }
        }
        auto& player = m_Game.Player();
        if (skill == VillageHeroSkill::Heal && HealingAlly(npc, PlayerEntity) && inRange(player)
            && player.health < m_Game.MaxHealth())
        {
            const float restored =
                (std::min)(m_Game.MaxHealth() - player.health, m_Game.MaxHealth() * .33f);
            player.health += restored;
            m_Game.AddCombatText(player.WorldX(),
                                 player.WorldY(),
                                 "+" + std::to_string(int(std::lround(restored))),
                                 Color(.6f, 1, .72f));
            ++count;
        }
        if (!count)
        {
            return false;
        }
    }
    if (skill != VillageHeroSkill::Revive)
    {
        seat.skillReadyAt = m_Time + SkillCooldown(skill);
    }
    if (skill == VillageHeroSkill::Revive || skill == VillageHeroSkill::Heal
        || skill == VillageHeroSkill::Purify || skill == VillageHeroSkill::Supplies)
    {
        npc.GainServiceExperience(NpcRules::AidExperience);
    }
    npc.lastResult = std::string(HeroSkillName(skill)) + " 발동";
    RecordWorldEvent(skill == VillageHeroSkill::Revive ? "hero_revive" : "hero_skill",
                     npc.profile.name + " · " + npc.lastResult + " (" + std::to_string(count) + ")",
                     affected ? affected->WorldPosition() : origin,
                     &npc,
                     affected);
    m_Game.m_FireVfx.HeroSkillBurst(m_Game,
                                    affected ? affected->WorldPosition() : origin,
                                    skill == VillageHeroSkill::Revive ? 1.2f : npc.heroCastRadius,
                                    npc.HeroTitle()->glow);
    return true;
}

bool NpcWorld::UpdateVillageHero(NpcActor& npc, float dt, NpcEntity priorityThreat)
{
    if (!npc.HeroTitle())
    {
        return false;
    }
    if (npc.heroCast != VillageHeroSkill::None)
    {
        if (m_Time < npc.heroCastEnd && !npc.vitals.frenzy)
        {
            if (const auto* target = Resolve(npc.heroTarget))
            {
                npc.heroCastCenter = target->WorldPosition();
                npc.AimAttackAnimation(target->WorldX() - npc.WorldX(),
                                       target->WorldY() - npc.WorldY());
            }
            return true;
        }
        const auto skill = npc.heroCast;
        const bool success = !npc.vitals.frenzy && ResolveHeroSkill(npc);
        npc.heroCast = VillageHeroSkill::None;
        ResetNpcAction(npc);
        npc.nextHeroCheck = m_Time + (success ? .5 : 2.5);
        const bool arrived =
            npc.heroJourney >= 0 && VillageAt(npc.WorldPosition()) == npc.heroJourney;
        if (success && npc.heroJourney >= 0 && !npc.heroReturning
            && (skill == VillageHeroSkill::Revive
                || (arrived
                    && (skill == VillageHeroSkill::Supplies || skill == VillageHeroSkill::Ambush))))
        {
            npc.heroJourneyDeadline = m_Time;
        }
        return true;
    }
    if (npc.vitals.frenzy)
    {
        return false;
    }

    const size_t home = size_t(npc.heroVillage);
    const auto duty = static_cast<HeroDuty>(home);
    const auto& seat = m_Heroes[home];
    const auto origin = npc.WorldPosition();
    const auto start = [&](VillageHeroSkill skill,
                           float radius,
                           double windup,
                           const Actor* target = nullptr,
                           NpcEntity entity = NoNpcEntity)
    {
        ResetNpcAction(npc);
        npc.heroCast = skill;
        npc.heroTarget = entity;
        npc.heroCastCenter = target ? target->WorldPosition() : origin;
        npc.heroCastRadius = radius;
        npc.heroCastStart = m_Time;
        npc.heroCastEnd = m_Time + windup;
        npc.lastResult = std::string(HeroSkillName(skill)) + " 준비";
        if (target)
        {
            npc.BeginAttackAnimation(target->WorldX() - origin.x,
                                     target->WorldY() - origin.y,
                                     float(windup),
                                     true);
        }
        return true;
    };
    const auto ready = [&](const Actor& actor, double range)
    {
        return DistanceBetween(origin, actor.WorldPosition()) <= range
               && m_Game.ClearShot(origin.x, origin.y, actor.WorldX(), actor.WorldY());
    };
    if (m_Time >= npc.nextHeroCheck)
    {
        npc.nextHeroCheck = m_Time + .65;
        const bool committed =
            npc.execution.phase == NpcPhase::Perform || npc.execution.phase == NpcPhase::Recover;
        if (duty == HeroDuty::Cathedral && npc.heroJourney >= 0 && !npc.heroReturning
            && m_Time >= seat.reviveReadyAt)
        {
            const auto* target = Npc(npc.heroJourneyTarget);
            if (target && CanReviveWithHero(npc, *target) && ready(*target, 6)
                && Walkable(target->WorldX(), target->WorldY()))
            {
                return start(VillageHeroSkill::Revive, 6, 2.2, target, target->Entity());
            }
        }
        if (!committed && m_Time >= seat.skillReadyAt)
        {
            if (duty == HeroDuty::Seekers || duty == HeroDuty::Outlaws)
            {
                for (const auto& report : npc.knowledge)
                {
                    if (duty == HeroDuty::Seekers && priorityThreat
                        && report.entity != priorityThreat)
                    {
                        continue;
                    }
                    auto* target = Resolve(report.entity);
                    if (!target || !Alive(report.entity) || InsideSanctuary(origin.x, origin.y)
                        || InsideSanctuary(target->WorldX(), target->WorldY()))
                    {
                        continue;
                    }
                    if (duty == HeroDuty::Seekers && report.entity >= 10000 && ready(*target, 10))
                    {
                        return start(VillageHeroSkill::Hunt, 10, .7, target, report.entity);
                    }
                    const auto* victim = Npc(report.entity);
                    if (duty == HeroDuty::Outlaws && victim && victim->profile.village != home
                        && !HeroFriendlyVillage(home, victim->profile.village)
                        && (report.hostile
                            || (!npc.heroReturning && npc.heroJourney >= 0
                                && VillageAt(target->WorldPosition()) == npc.heroJourney))
                        && ready(*target, 4))
                    {
                        return start(VillageHeroSkill::Ambush, 4, .55, target, report.entity);
                    }
                }
            }
            else if (duty == HeroDuty::Iron
                     && (npc.mode == NpcMode::Combat || npc.mode == NpcMode::Evacuate))
            {
                return start(VillageHeroSkill::Ward, 6, .55);
            }
            else if (duty != HeroDuty::Iron)
            {
                constexpr VillageHeroSkill aid[] = {VillageHeroSkill::Heal,
                                                    VillageHeroSkill::Purify,
                                                    VillageHeroSkill::None,
                                                    VillageHeroSkill::Supplies};
                if (duty == HeroDuty::Market && npc.heroJourney >= 0 && !npc.heroReturning
                    && VillageAt(origin) == npc.heroJourney)
                {
                    return start(VillageHeroSkill::Supplies, 6, .9);
                }
                const auto needsAid = [&](const NpcActor& ally)
                {
                    return ally.vitals.health < ally.vitals.maxHealth * .78f
                           || (duty == HeroDuty::Dawn && ally.vitals.corruption >= 20
                               && ally.vitals.corruption < MutationThreshold);
                };
                if (duty == HeroDuty::Cathedral
                    && m_Game.Player().health < m_Game.MaxHealth() * .78f
                    && HealingAlly(npc, PlayerEntity) && ready(m_Game.Player(), 6))
                {
                    return start(VillageHeroSkill::Heal, 6, .9);
                }
                for (ActorId id : NearbyNpcs(origin, 6))
                {
                    const auto* ally = static_cast<const NpcActor*>(m_Game.Scene().Find(id));
                    if (ally && needsAid(*ally) && HealingAlly(npc, ally->Entity())
                        && ready(*ally, 6))
                    {
                        return start(aid[home], 6, .9);
                    }
                }
            }
        }
        if (!committed && duty == HeroDuty::Cathedral && m_Time >= seat.reviveReadyAt
            && npc.heroJourney < 0 && !npc.heroReturning)
        {
            const NpcActor* nearest = nullptr;
            const NpcActor* requested = nullptr;
            double best = std::numeric_limits<double>::max();
            for (ActorId id : m_Actors)
            {
                const auto* patient = static_cast<const NpcActor*>(m_Game.Scene().Find(id));
                if (!patient || !CanReviveWithHero(npc, *patient)
                    || !Walkable(patient->WorldX(), patient->WorldY()))
                {
                    continue;
                }
                const auto distance = DistanceBetween(origin, patient->WorldPosition());
                if (ready(*patient, 6))
                {
                    return start(VillageHeroSkill::Revive, 6, 2.2, patient, patient->Entity());
                }
                if (m_Time < patient->revivalRetryAt)
                {
                    continue;
                }
                const int location = VillageAt(patient->WorldPosition());
                if (location == int(home) && distance < best)
                {
                    best = distance;
                    nearest = patient;
                }
                else if (location >= 0 && location != int(home) && patient->vitals.revivalDelivered
                         && (!requested || patient->vitals.revivalRequest < requested->vitals.revivalRequest))
                {
                    requested = patient;
                }
            }
            const bool canLeave = !m_Societies[home].underAttack && !m_Societies[home].threatened
                                  && npc.vitals.health >= npc.vitals.maxHealth * .70f
                                  && npc.bossHuntMusterUntil <= m_Time;
            const auto* patient = nearest ? nearest : (canLeave ? requested : nullptr);
            if (patient && npc.heroJourney < 0 && npc.mode == NpcMode::Daily
                && npc.mission.type == VillageMission::None && m_Time >= npc.heroNextRouteRetry)
            {
                npc.heroJourney = VillageAt(patient->WorldPosition());
                npc.heroJourneyTarget = patient->Entity();
                npc.revivalRouteFailures = 0;
                npc.heroJourneyDeadline =
                    m_Time + JourneyBudget(origin, patient->WorldPosition(), npc.MoveSpeed());
                ResetNpcAction(npc);
                RecordWorldEvent("hero_journey",
                                 npc.profile.name + " · " + Villages[size_t(npc.heroJourney)].name
                                     + "의 " + patient->profile.name + " 부활 지원 출발",
                                 origin,
                                 &npc,
                                 patient,
                                 patient->vitals.revivalRequest);
            }
        }
        if (!committed && npc.heroJourney < 0 && npc.mode == NpcMode::Daily
            && m_Time >= npc.heroNextRouteRetry && m_Time >= seat.skillReadyAt
            && (duty == HeroDuty::Iron || duty == HeroDuty::Market || duty == HeroDuty::Outlaws))
        {
            for (size_t village = 0; village < Villages.size(); ++village)
            {
                if (home == village)
                {
                    continue;
                }
                const bool friendly = HeroFriendlyVillage(home, village);
                const auto& town = m_Economies[village];
                const auto& stock = m_Economies[home];
                const bool mission =
                    duty == HeroDuty::Iron     ? friendly && m_Societies[village].threatened
                    : duty == HeroDuty::Market ? friendly && (town.food < 85 || town.medicine < 40)
                                                     && (stock.food > 60 || stock.medicine > 25)
                                               : m_Societies[home].relations[village] <= -25;
                if (mission)
                {
                    npc.heroJourney = int(village);
                    npc.heroJourneyDeadline =
                        m_Time + JourneyBudget(origin, Villages[village].center, npc.MoveSpeed());
                    ResetNpcAction(npc);
                    RecordWorldEvent("hero_journey",
                                     npc.profile.name + " → " + Villages[village].name
                                         + (duty == HeroDuty::Iron     ? " 방위 지원"
                                            : duty == HeroDuty::Market ? " 구호 물자 수송"
                                                                       : " 매복 원정"),
                                     origin,
                                     &npc);
                    break;
                }
            }
        }
        if ((duty == HeroDuty::Dawn || duty == HeroDuty::Seekers) && npc.mode == NpcMode::Daily
            && npc.execution.phase == NpcPhase::Complete && m_Time >= npc.nextDecision
            && m_Time >= npc.heroNextRouteRetry && npc.vitals.health >= npc.vitals.maxHealth * .65f)
        {
            NpcCandidate patrol;
            patrol.action = duty == HeroDuty::Dawn ? NpcAction::Patrol : NpcAction::Hunt;
            patrol.destination = ActivityPoint(npc, patrol.action);
            patrol.allowed = true;
            npc.heroNextRouteRetry = m_Time + 15;
            if (Start(npc, patrol))
            {
                return true;
            }
        }
    }
    if (npc.heroJourney < 0)
    {
        return false;
    }
    const size_t destination = size_t(npc.heroJourney);
    const auto* corpse = Npc(npc.heroJourneyTarget);
    if (duty == HeroDuty::Cathedral && !npc.heroReturning && corpse && !corpse->vitals.alive
        && m_Time >= npc.heroJourneyDeadline)
    {
        DeferRevival(npc, "지원 시간 초과");
    }
    const bool recall =
        m_Time >= npc.heroJourneyDeadline
        || (duty == HeroDuty::Cathedral && (!corpse || !CanReviveWithHero(npc, *corpse)))
        || (duty == HeroDuty::Iron
            && (!HeroFriendlyVillage(home, destination) || !m_Societies[destination].threatened))
        || (duty == HeroDuty::Market && !HeroFriendlyVillage(home, destination))
        || (duty == HeroDuty::Outlaws && HeroFriendlyVillage(home, destination));
    if (!npc.heroReturning && recall)
    {
        ResetNpcAction(npc);
        npc.heroReturning = true;
        npc.heroJourneyDeadline = m_Time + JourneyBudget(origin, npc.home, npc.MoveSpeed());
        npc.heroNextRouteRetry = m_Time;
    }
    if (npc.heroReturning
        && (DistanceBetween(origin, npc.home) <= 1 || m_Time >= npc.heroJourneyDeadline))
    {
        ResetNpcAction(npc);
        npc.heroJourney = -1;
        npc.heroJourneyTarget = NoNpcEntity;
        npc.heroReturning = false;
        npc.heroNextRouteRetry = m_Time + 35;
        return false;
    }
    if (npc.mode != NpcMode::Daily || npc.execution.phase != NpcPhase::Complete)
    {
        return false;
    }
    if (m_Time < npc.heroNextRouteRetry)
    {
        return true;
    }
    const auto center = Villages[destination].center;
    const WorldPoint goal = npc.heroReturning ? npc.home
                            : corpse          ? corpse->WorldPosition()
                                              : WorldPoint{center.x - 4, center.y + 3};
    npc.lastResult = npc.heroReturning ? "영웅 임무를 마치고 귀환 중"
                                       : std::string(Villages[destination].name) + " 영웅 임무 중";
    const bool outbound = duty == HeroDuty::Cathedral && !npc.heroReturning && corpse;
    if (outbound && ready(*corpse, 6))
    {
        return true;
    }
    if (DistanceBetween(origin, goal) > (outbound ? .18 : 1.0)
        && Travel(npc, goal, dt) == TravelResult::Unreachable)
    {
        if (outbound && ++npc.revivalRouteFailures >= 3)
        {
            DeferRevival(npc, "사망 위치로 이동 불가");
            return true;
        }
        npc.heroNextRouteRetry = m_Time + 2;
        npc.nextPath = 0;
    }
    return true;
}
