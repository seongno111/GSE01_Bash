#pragma once
#include "GameActors.h"
#include <array>
#include <deque>
#include <map>
#include <vector>

class NpcWorld;
using NpcEntity = std::uint64_t;
constexpr NpcEntity NoNpcEntity = 0;
constexpr NpcEntity PlayerEntity = 1;

enum class NpcRole
{
    Priest,
    Knight,
    Adventurer,
    Raider,
    Merchant
};
enum class NpcGoal
{
    Health,
    Wealth,
    Wisdom,
    Faith,
    Power
};
enum class NpcMode
{
    Daily,
    Alert,
    Combat,
    Evacuate,
    Interaction,
    Dead
};
enum class NpcAction
{
    Observe,
    Work,
    Rest,
    Eat,
    Patrol,
    Hunt,
    Raid,
    Trade,
    Bless,
    Pray,
    Train,
    Reflect,
    Heal,
    Purify,
    DawnOil,
    Flee,
    Attack,
    Guard,
    ReturnHome,
    Count
};
enum class NpcPhase
{
    Prepare,
    Approach,
    Perform,
    Recover,
    Complete
};

constexpr size_t NpcActionCount = static_cast<size_t>(NpcAction::Count);
const char* NpcRoleName(NpcRole role);
const char* NpcGoalName(NpcGoal goal);
const char* NpcActionName(NpcAction action);
const char* NpcActivityName(NpcRole role, NpcAction action);
const char* NpcActionId(NpcAction action);
const char* NpcModeName(NpcMode mode);
const char* NpcPhaseName(NpcPhase phase);

struct NpcWeapon
{
    const char* name;
    float range;
    float windup;
    float recovery;
    float damageScale;
    float speed;
};

const NpcWeapon& NpcWeaponFor(NpcRole role);

struct NpcProfile
{
    std::uint64_t id = 0;
    size_t village = 0;
    std::string name;
    NpcRole role = NpcRole::Adventurer;
    NpcGoal goal = NpcGoal::Wealth;
    float courage = 0.5f;
    float compassion = 0.5f;
    float duty = 0.5f;
    float greed = 0.5f;
    float faith = 0.5f;
    float caution = 0.5f;
    float raidWeight = 0;
    float corruptionWeight = 0;
    float temperature = 1;
};

struct NpcVitals
{
    float health = 100;
    float maxHealth = 100;
    float fatigue = 0.15f;
    float hunger = 0.15f;
    float morale = 0.8f;
    float corruption = 0;
    float holyPower = 20;
    float strength = 10;
    float wisdom = 0;
    float armor = 0;
    float moveSpeed = 2;
    int gold = 30;
    int food = 3;
    int medicine = 1;
    int goods = 0;
    int dawnOil = 0;
    bool alive = true;
    bool frenzy = false;
    std::uint64_t revivalRequest = 0;
    bool revivalDelivered = false;
};

struct NpcBirthStats
{
    float health;
    float strength;
    float holyPower;
    float wisdom;
    float armor;
    float speed;
    int gold;
};

inline constexpr std::array<NpcBirthStats, 5> NpcBirthByRole = {{{135, 12, 90, 28, 4, 1.9f, 25},
                                                                 {225, 27, 30, 10, 12, 1.8f, 35},
                                                                 {165, 20, 22, 22, 5, 2.35f, 40},
                                                                 {160, 25, 10, 8, 6, 2.5f, 20},
                                                                 {140, 11, 20, 26, 3, 2.1f, 100}}};

namespace NpcRules
{
    inline constexpr int MaxPersonalLevel = 8;
    inline constexpr int MonsterKillExperience = 8;
    inline constexpr int BossKillExperience = 24;
    inline constexpr int ExpeditionExperience = 12;
    inline constexpr int AidExperience = 4;
    inline constexpr int TradeExperience = 3;
    inline constexpr double ServiceExperienceInterval = 30;
    inline constexpr double BossHuntDepartureInterval = 8 * 60;

    constexpr double FirstBossHuntDelay(size_t village)
    {
        return 90 + 12 * double(village);
    }

    constexpr int ExperienceRequired(int personalLevel)
    {
        return 100 + (personalLevel - 1) * 60;
    }

    inline constexpr float TrainingHealthCap = 300;
    inline constexpr float TrainingStrengthCap = 50;
    inline constexpr float PriestHealRange = 6;
    inline constexpr float PriestHealCost = 8;
    inline constexpr float PriestAttackCost = 4;
    inline constexpr float PriestFallbackDamage = .60f;
    inline constexpr double SightRange = 13;
    inline constexpr double HeroSightRange = 20;
    inline constexpr float HeroMoveMultiplier = 1.45f;
    inline constexpr float PriestHolyRegeneration = 3;
    inline constexpr double PriestHealScanInterval = .35;
    inline constexpr double PriestHealCastSeconds = 1;
    inline constexpr double PriestHealCooldown = 4;
    inline constexpr float PriestHealFlat = 20;
    inline constexpr float PriestHealFraction = .22f;
} // namespace NpcRules

enum class VillageHeroSkill
{
    None,
    Revive,
    Heal,
    Purify,
    Ward,
    Supplies,
    Hunt,
    Ambush
};

const char* HeroSkillName(VillageHeroSkill skill);

struct VillageHeroDefinition
{
    const char* title;
    const char* skills;
    float health;
    float strength;
    float armor;
    std::array<float, 3> glow;
};

// Ordered by Villages. The title is independent of the holder's ordinary occupation.
inline constexpr std::array<VillageHeroDefinition, 6> VillageHeroCatalog = {
    {{"잿불의 대사제", "재의 부활 · 자비의 원", 2.8f, 1.9f, 2.0f, {4.2f, 2.25f, .45f}},
     {"새벽의 정화자", "새벽 정화", 2.6f, 2.0f, 2.0f, {2.7f, 4.0f, 1.3f}},
     {"철벽의 수호장", "철벽 결계", 3.0f, 2.1f, 2.3f, {1.05f, 2.45f, 4.5f}},
     {"황금 인장의 대상인", "황금 구호대", 2.5f, 2.0f, 2.0f, {4.3f, 2.7f, .2f}},
    {"잿길의 파수꾼", "잿길의 일격", 2.5f, 2.25f, 1.9f, {.65f, 3.8f, 3.1f}},
     {"검은 이빨의 우두머리", "검은 이빨 매복", 2.6f, 2.3f, 2.0f, {3.9f, .35f, 2.3f}}}};

struct VillageHeroProgress
{
    NpcEntity holder = NoNpcEntity;
    NpcEntity previousHolder = NoNpcEntity;
    unsigned generations = 0;
    double skillReadyAt = 0;
    double reviveReadyAt = 0;
};

enum class VillageMission
{
    None,
    Courier,
    Blessing,
    Support,
    Raid,
    Relocate,
    BossHunt
};

const char* VillageMissionName(VillageMission mission);

struct VillageKnowledge
{
    WorldPoint position;
    float alignment = 0;
    double observedAt = -1;
    size_t sourceVillage = 0;
    bool threatened = false;
    float geographicRisk = 0;
};

struct NpcMission
{
    VillageMission type = VillageMission::None;
    size_t destination = 0;
    bool returning = false;
    bool arrived = false;
    double deadline = 0;
    double serviceUntil = 0;
    double nextService = 0;
    unsigned pathFailures = 0;
    int survivorLimit = 0;
    bool regrouping = false;
};

struct NpcMemory
{
    NpcEntity entity = NoNpcEntity;
    WorldPoint position;
    double seenAt = -100;
    float healthRatio = 1;
    bool hostile = false;
    std::string source = "목격";
};

struct NpcSupportCall
{
    NpcEntity caller = NoNpcEntity;
    NpcEntity threat = NoNpcEntity;
    WorldPoint position{};
    double expires = 0;
};

struct NpcRelation
{
    float trust = 0;
    float grudge = 0;
};

struct NpcCandidate
{
    NpcAction action = NpcAction::Observe;
    NpcEntity target = NoNpcEntity;
    WorldPoint destination;
    bool allowed = false;
    std::string reason;
    float base = 0;
    float personality = 0;
    float need = 0;
    float relation = 0;
    float situation = 0;
    float goal = 0;
    float cost = 0;
    float continuity = 1;
    float repetition = 1;
    float weight = 0;
    double probability = 0;
};

struct NpcExecution
{
    NpcAction action = NpcAction::Observe;
    NpcPhase phase = NpcPhase::Complete;
    NpcEntity target = NoNpcEntity;
    WorldPoint destination;
    std::uint64_t id = 0;
    double startedAt = 0;
    double phaseUntil = 0;
    double timeBudget = 15;
    bool applied = false;
    bool playerRequest = false;
    bool tactical = false;
    std::uint64_t reservation = 0;

    bool IsTacticalRetreat() const
    {
        return tactical && action == NpcAction::Flee && phase != NpcPhase::Complete;
    }
};

class NpcActor final : public GameActor
{
public:

    NpcActor(Prototype& game, NpcWorld& world, NpcProfile profile, WorldPoint home);
    void ApplyLevelScaling(int playerLevel);
    void GainExperience(int amount);
    void GainServiceExperience(int amount);
    bool RefreshBirthStats();
    void SetHeroTitle(int village);

    const VillageHeroDefinition* HeroTitle() const
    {
        return heroVillage >= 0 ? &VillageHeroCatalog[size_t(heroVillage)] : nullptr;
    }

    double SightRange() const
    {
        return HeroTitle() ? NpcRules::HeroSightRange : NpcRules::SightRange;
    }

    float MoveSpeed() const
    {
        return vitals.moveSpeed * (HeroTitle() ? NpcRules::HeroMoveMultiplier : 1);
    }
    bool DrawNpcModel(Renderer& renderer);
    bool IsMutated() const;
    WorldPoint RenderPosition() const override;
    void Update(float dt) override;
    void Draw(Renderer& renderer) override;
    void DrawOverlay(Renderer& renderer) override;

    bool HasOverlay() const override
    {
        return true;
    }

    NpcEntity Entity() const
    {
        return 100 + profile.id;
    }

    NpcProfile profile;
    NpcVitals vitals;
    NpcBirthStats birth{};
    int scalingLevel = 1;
    int personalLevel = 1;
    int experience = 0;
    double nextServiceExperienceAt = 0;
    int heroVillage = -1;
    double heroWardUntil = 0;
    double nextHeroCheck = 0;
    VillageHeroSkill heroCast = VillageHeroSkill::None;
    NpcEntity heroTarget = NoNpcEntity;
    WorldPoint heroCastCenter{};
    float heroCastRadius = 0;
    double heroCastStart = 0;
    double heroCastEnd = 0;
    int heroJourney = -1;
    NpcEntity heroJourneyTarget = NoNpcEntity;
    double heroJourneyDeadline = 0;
    double heroNextRouteRetry = 0;
    double revivalRetryAt = 0;
    unsigned revivalRouteFailures = 0;
    bool heroReturning = false;
    double nextPriestHealCheck = 0;
    NpcMission mission;
    double nextMigration = 45;
    unsigned migrations = 0;
    std::string migrationReason;
    WorldPoint migrationHome;
    std::map<size_t, VillageKnowledge> villageKnowledge;
    WorldPoint home;
    NpcMode mode = NpcMode::Daily;
    NpcExecution execution;
    std::vector<NpcMemory> knowledge;
    std::map<NpcEntity, NpcRelation> relations;
    std::array<double, NpcActionCount> cooldown{};
    std::array<std::uint64_t, NpcActionCount> routeVisits{};
    std::map<std::pair<NpcAction, NpcEntity>, double> failedUntil;
    std::deque<std::pair<NpcAction, double>> history;
    std::vector<NpcCandidate> candidates;
    std::vector<WorldPoint> path;
    size_t pathIndex = 0;
    double nextPath = 0;
    double nextSense = 0;
    NpcSupportCall supportCall;
    double nextSupportCall = 0;
    double bossHuntMusterUntil = 0;
    double nextDecision = 0;
    double calmSince = 0;
    double lastHurt = -100;
    std::uint64_t randomState = 1;
    std::uint64_t decisions = 0;
    double lastRoll = 0;
    WorldPoint activityAnchor;
    double stationaryTime = 0;
    double distanceTravelled = 0;
    double stalledTime = 0;
    std::uint64_t completedActions = 0;
    std::uint64_t failedActions = 0;
    bool distant = false;
    std::string lastResult = "마을에 도착했다";

private:

    WorldPoint m_TickMovement{};
    NpcWorld& m_World;
};

// Scores only eligible actions; one RNG sample per decision, no per-weight noise.
class NpcBrain
{
public:

    static void Score(NpcActor& npc, double now);
    static size_t Choose(NpcActor& npc);
};

class CarrierBirdActor final : public GameActor
{
public:

    CarrierBirdActor(Prototype& game, NpcWorld& world);
    void Draw(Renderer& renderer) override;

private:

    NpcWorld& m_World;
};

class NpcMissileActor final : public GameActor
{
public:

    NpcMissileActor(Prototype& game,
                    NpcWorld& world,
                    NpcEntity owner,
                    NpcEntity target,
                    NpcRole role,
                    WorldPoint origin,
                    WorldPoint aim,
                    float damage,
                    bool priestFallback = false);
    void Update(float dt) override;
    void Draw(Renderer& renderer) override;

private:

    NpcWorld& m_World;
    NpcEntity m_Owner;
    NpcEntity m_Target;
    NpcRole m_Role;
    bool m_PriestFallback;
    WorldPoint m_Direction;
    float m_Damage;
    float m_Remaining;
};
