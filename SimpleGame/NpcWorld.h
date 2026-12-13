#pragma once
#include "NpcAI.h"
#include "Villages.h"
#include "SaveTypes.h"
#include <filesystem>
#include <chrono>
#include <set>
#include <future>
#include <memory>
#include <memory>

class NpcWorld
{
public:

    NpcWorld(Prototype& game, std::uint64_t seed);
    ~NpcWorld();
    void Update(float dt);
    void UpdateActor(NpcActor& npc, float dt);
    bool Key(unsigned char key);
    void DrawHUD(Renderer& renderer);
    void DrawForwardCamps(Renderer& renderer) const;
    bool PlayerCanTarget(const NpcActor& npc) const;
    bool HitByPlayer(double x, double y, float damage, bool allowPK);
    void HitByPlayer(NpcActor& npc, float damage, float stun);
    bool HitByMonster(double x, double y, float damage, ActorId source = InvalidActor);
    Actor* EnemyTarget(const EnemyActor& enemy) const;
    void MonsterDamage(Actor& target, float damage, const EnemyActor* source = nullptr);
    void OnEnemyDefeated(const EnemyActor& enemy);

    const std::vector<ActorId>& Actors() const
    {
        return m_Actors;
    }

    const NpcActor* VillageHero(size_t village) const
    {
        return Npc(m_Heroes.at(village).holder);
    }

    bool PKEnabled() const
    {
        return m_PK;
    }

    NpcActor* Selected() const;

    double Time() const
    {
        return m_Time;
    }

    double TickFraction() const
    {
        return m_Accumulator / TickSeconds;
    }

    std::uint64_t Seed() const
    {
        return m_Seed;
    }

    struct PerformanceStats
    {
        std::uint64_t pathCalls = 0;
        std::uint64_t pathNodes = 0;
        double exportMs = 0;
        double monitorCaptureMs = 0;
        double monitorWorkerMs = 0;
        double monitorAgeMs = -1;
        std::uint64_t monitorSkipped = 0;
        bool monitorPending = false;
    };

    const PerformanceStats& Performance() const
    {
        return m_Performance;
    }

    bool ExportLog();
    void RecordWorldEvent(const std::string& type,
                          const std::string& text,
                          WorldPoint position,
                          const Actor* actor = nullptr,
                          const Actor* subject = nullptr,
                          std::uint64_t sourceEvent = 0);

private:

    friend class NpcMissileActor;
    friend class ProgressSave;

    struct Reservation
    {
        NpcEntity owner = NoNpcEntity;
        double until = 0;
    };

    struct Request
    {
        NpcEntity npc = NoNpcEntity;
        NpcAction action = NpcAction::Observe;
        double expires = 0;
    };

    struct WorldEvent
    {
        std::uint64_t id = 0;
        double time = 0;
        std::string type;
        std::string text;
        WorldPoint position;
        ActorId actor = InvalidActor;
        std::string actorName;
        ActorId subject = InvalidActor;
        std::string subjectName;
        std::uint64_t sourceEvent = 0;
        std::vector<ActorId> knowers;

        NLOHMANN_DEFINE_TYPE_INTRUSIVE(WorldEvent,
                                       id,
                                       time,
                                       type,
                                       text,
                                       position,
                                       actor,
                                       actorName,
                                       subject,
                                       subjectName,
                                       sourceEvent,
                                       knowers)
    };

    struct Conduct
    {
        int care = 0;
        int violence = 0;

        NLOHMANN_DEFINE_TYPE_INTRUSIVE(Conduct, care, violence)
    };

    NpcActor* Npc(NpcEntity entity) const;
    Actor* Resolve(NpcEntity entity) const;
    NpcEntity Entity(const Actor& actor) const;
    bool Alive(NpcEntity entity) const;
    bool Visible(const NpcActor& npc, NpcEntity entity) const;
    bool Hostile(const NpcActor& npc, NpcEntity entity) const;
    bool HealingAlly(const NpcActor& npc, NpcEntity entity) const;
    bool TryPriestHealing(NpcActor& npc);

    struct ThreatAssessment
    {
        const NpcMemory* closest = nullptr;
        const NpcMemory* objective = nullptr;
        const NpcMemory* villageThreat = nullptr;
        unsigned count = 0;
        bool boss = false;
    };

    ThreatAssessment AssessThreats(const NpcActor& npc) const;
    bool HeroVillageThreat(const NpcActor& npc, WorldPoint position) const;
    bool NeedsRetreat(const NpcActor& npc, const ThreatAssessment& threat) const;
    void RequestCombatSupport(NpcActor& npc, const ThreatAssessment& threat);
    void CallForSupport(NpcActor& npc, NpcEntity enemy, unsigned threats, bool atHome);
    WorldPoint ForwardCampPoint(size_t target, size_t village) const;
    void EstablishForwardCamp(NpcActor& npc);
    bool UpdateBossHuntRetreat(NpcActor& npc, const ThreatAssessment& threat, float dt);
    bool UpdateVillageRetreat(NpcActor& npc, const ThreatAssessment& threat, float dt);
    bool RespondToThreat(NpcActor& npc, const ThreatAssessment& threat, float dt);
    WorldPoint VillageRetreatPoint(const NpcActor& npc, bool repath) const;
    void RefreshVillageHeroes();
    void SucceedVillageHero(size_t village, const NpcActor* predecessor = nullptr);
    void ResetNpcAction(NpcActor& npc);
    bool UpdateVillageHero(NpcActor& npc, float dt, NpcEntity priorityThreat);
    bool ResolveHeroSkill(NpcActor& npc);
    bool HeroFriendlyVillage(size_t home, size_t other) const;
    bool CanReviveWithHero(const NpcActor& hero, const NpcActor& patient) const;
    void DeferRevival(NpcActor& hero, const char* reason);
    void Sense(NpcActor& npc);
    void Decide(NpcActor& npc);
    void BuildCandidates(NpcActor& npc);
    WorldPoint ActivityPoint(const NpcActor& npc, NpcAction action) const;
    bool Start(NpcActor& npc, const NpcCandidate& choice, bool request = false);
    void Execute(NpcActor& npc, float dt);
    bool Apply(NpcActor& npc);
    void Finish(NpcActor& npc, bool success, const std::string& reason);
    enum class TravelResult
    {
        Pending,
        Moving,
        Unreachable
    };

    TravelResult Travel(NpcActor& npc, WorldPoint target, float dt);
    TravelResult BuildPath(NpcActor& npc, WorldPoint target);
    bool Walkable(double x, double y) const;
    bool CanReserve(std::uint64_t resource, NpcEntity owner) const;
    std::uint64_t Resource(const NpcActor& npc, NpcAction action, NpcEntity target) const;
    void Release(NpcActor& npc);
    void Damage(NpcEntity attacker, NpcEntity target, float amount, bool robbery = false);
    bool Crime(NpcEntity attacker, NpcEntity target);
    void SpreadRumors();
    void Event(const std::string& text);
    void LogDecision(const NpcActor& npc);
    bool RequestInteraction(NpcAction action);
    bool InVillage(WorldPoint p) const;
    struct MonitorSnapshot;

    struct MonitorExportResult
    {
        bool monitorWritten = false;
        bool logWritten = true;
        unsigned long monitorError = 0;
        double workerMs = 0;
    };

    bool ExportMonitor();
    void PollMonitorExport();
    std::shared_ptr<MonitorSnapshot> CaptureMonitorSnapshot();
    static MonitorExportResult WriteMonitorSnapshot(const MonitorSnapshot& snapshot);
    static bool WriteDiagnosticSnapshot(const MonitorSnapshot& snapshot);
    void InitializeSociety();
    void UpdateSociety();
    bool UpdateMission(NpcActor& npc, float dt);
    void ExchangeVillageKnowledge(NpcActor& npc, size_t village);
    void InitializeOutposts();
    EnemyActor* EnsureOutpostBoss(size_t index);
    void RestoreOutpostBosses();
    void RespawnOutpostMember(EnemyActor& enemy, WorldPoint home);
    void RefillOutpostOnBossReturn(size_t index, EnemyActor& boss);
    int OutpostPopulation(size_t index) const;
    bool CanMusterBossHunt(const NpcActor& npc) const;
    bool CanJoinBossHunt(const NpcActor& npc) const;
    std::vector<NpcActor*>
    BossHuntVolunteers(size_t village, int maximum, int reserved, bool includeRecovering = false);
    bool UpdateBossHuntMuster(NpcActor& npc, float dt);
    void AssignBossHunt(NpcActor& npc, size_t target, int survivorLimit, double deadline);
    bool DispatchBossHunt(size_t village, int residents);
    void UpdateBossHuntSupport(size_t target, const NpcActor& expedition, int activeMembers);
    bool UpdateBossHunt(NpcActor& npc, float dt);
    void UpdateOutposts();
    bool UpdateOutpostEnemy(EnemyActor& enemy, float dt);
    void VillageIncident(size_t from, size_t to, float amount);
    void SendRevivalRequest(NpcActor& patient);
    void UpdateCommunication();
    void UpdateMigrationChoices();
    bool UpdateMigration(NpcActor& npc, float dt);
    float GeographicRisk(size_t village) const;
    bool FindMigrationHome(size_t village, WorldPoint& home) const;
    double JourneyBudget(WorldPoint from, WorldPoint to, float speed) const;
    void RebuildNpcSpatialIndex();
    std::vector<ActorId> NearbyNpcs(WorldPoint position, double radius) const;
    using SpatialIndex = std::map<std::pair<int, int>, std::vector<std::uint64_t>>;
    static std::vector<std::uint64_t>
    Nearby(const SpatialIndex& index, WorldPoint position, double radius);

    friend class EnemyActor;

    struct VillageSociety
    {
        float alignment = 0;
        bool threatened = false;
        bool underAttack = false;
        double nextDispatch = 0;
        unsigned dispatches = 0;
        double nextBossHunt = 0;
        double bossHuntInterval = 0;
        unsigned bossHunts = 0;
        std::string bossHuntStatus;
        double nextPost = 3;
        unsigned postsSent = 0;
        unsigned postsReceived = 0;
        unsigned immigrants = 0;
        unsigned emigrants = 0;
        std::map<size_t, VillageKnowledge> known;
        std::array<float, Villages.size()> relations{};
        std::array<float, Villages.size()> incidents{};

        NLOHMANN_DEFINE_TYPE_INTRUSIVE_WITH_DEFAULT(VillageSociety,
                                                    alignment,
                                                    threatened,
                                                    nextDispatch,
                                                    dispatches,
                                                    nextBossHunt,
                                                    bossHuntInterval,
                                                    bossHunts,
                                                    nextPost,
                                                    postsSent,
                                                    postsReceived,
                                                    immigrants,
                                                    emigrants,
                                                    known,
                                                    relations,
                                                    incidents)
    };

    struct EnemyOutpost
    {
        std::vector<ActorId> members;
        ActorId boss = InvalidActor; // Rebound from the saved roster.
        double nextSpawn = 0;
        double nextExpansion = 40;
        double nextWave = 45;
        double nextReinforcement = 0;
        bool expeditionHeroDispatched = false;
        WorldPoint forwardCamp{};
        bool campPlanned = false;
        double rallyUntil = 0;
        float radius = 18;
        unsigned waves = 0;
        unsigned spawned = 0;

        NLOHMANN_DEFINE_TYPE_INTRUSIVE_WITH_DEFAULT(EnemyOutpost,
                                                    members,
                                                    nextSpawn,
                                                    nextExpansion,
                                                    nextWave,
                                                    nextReinforcement,
                                                    expeditionHeroDispatched,
                                                    forwardCamp,
                                                    campPlanned,
                                                    rallyUntil,
                                                    radius,
                                                    waves,
                                                    spawned)
    };

    std::array<VillageSociety, Villages.size()> m_Societies{};
    std::array<VillageHeroProgress, Villages.size()> m_Heroes{};
    std::array<ActorId, Villages.size()> m_VillageRoots{};
    std::vector<EnemyOutpost> m_Outposts;
    double m_NextWorldSimulation = 0;
    double m_NextMigrationReview = 25;
    size_t m_RumorCursor = 0;
    SpatialIndex m_NpcSpatialIndex;
    SpatialIndex m_EnemySpatialIndex;

    struct CarrierPost
    {
        std::uint64_t id = 0;
        size_t source = 0;
        size_t destination = 0;
        double departedAt = 0;
        double arrivesAt = 0;
        ActorId bird = InvalidActor;
        std::map<size_t, VillageKnowledge> reports;
        std::vector<WorldEvent> events;

        NLOHMANN_DEFINE_TYPE_INTRUSIVE(CarrierPost,
                                       id,
                                       source,
                                       destination,
                                       departedAt,
                                       arrivesAt,
                                       bird,
                                       reports,
                                       events)
    };

    void LaunchCarrier(CarrierPost post);
    std::vector<CarrierPost> m_CarrierPosts;
    std::uint64_t m_NextCarrierPost = 1;

    PerformanceStats m_Performance;
    Prototype& m_Game;
    std::uint64_t m_Seed;
    std::vector<ActorId> m_Actors;
    std::vector<ActorId> m_Enemies;
    std::map<std::uint64_t, Reservation> m_Reservations;
    std::deque<Request> m_Requests;
    std::deque<std::string> m_Log;
    std::deque<std::string> m_Events;
    std::deque<WorldEvent> m_WorldEvents;
    std::map<std::string, std::uint64_t> m_EventCounts;
    std::map<ActorId, Conduct> m_Conduct;
    std::set<std::pair<ActorId, ActorId>> m_UnlawfulConflicts;
    std::uint64_t m_NextWorldEvent = 1;
    double m_NextRumor = 3;
    std::filesystem::path m_LogDirectory;
    double m_Time = 0;
    static constexpr double TickSeconds = 0.05;
    double m_Accumulator = 0;
    double m_NextExport = 10;
    std::uint64_t m_NextExecution = 1;
    size_t m_Selected = 0;

    struct VillageEconomy
    {
        int treasury = 4200;
        int food = 420;
        int medicine = 210;
        int goods = 0;

        NLOHMANN_DEFINE_TYPE_INTRUSIVE(VillageEconomy, treasury, food, medicine, goods)
    };

    std::array<VillageEconomy, Villages.size()> m_Economies{};
    bool m_PK = false;
    bool m_Inspector = true;
    bool m_LogWarning = false;
    bool m_MonitorWarning = false;
    bool m_MonitorSlowWarning = false;
    std::string m_MonitorSession;
    std::uint64_t m_MonitorSequence = 0;
    std::chrono::steady_clock::time_point m_NextMonitor{};
    bool m_DiagnosticLogRequested = false;
    std::chrono::steady_clock::time_point m_MonitorCapturedAt{};
    std::chrono::steady_clock::time_point m_LastMonitorCompletedAt{};
    double m_LastMonitorWorkerMs = 0;
    std::uint64_t m_MonitorSkipped = 0;
    std::future<MonitorExportResult> m_MonitorExport;

public:

    struct SavedProgress
    {
        decltype(m_Time) Time{};
        decltype(m_Accumulator) Accumulator{};
        decltype(m_Economies) Economies{};
        decltype(m_Societies) Societies{};
        decltype(m_Outposts) Outposts{};
        decltype(m_Enemies) Enemies{};
        decltype(m_CarrierPosts) CarrierPosts{};
        decltype(m_NextCarrierPost) NextCarrierPost{};
        decltype(m_NextWorldSimulation) NextWorldSimulation{};
        decltype(m_NextMigrationReview) NextMigrationReview{};
        decltype(m_RumorCursor) RumorCursor{};
        decltype(m_Events) Events{};
        decltype(m_WorldEvents) WorldEvents{};
        decltype(m_EventCounts) EventCounts{};
        decltype(m_Conduct) Conduct{};
        decltype(m_UnlawfulConflicts) UnlawfulConflicts{};
        decltype(m_NextWorldEvent) NextWorldEvent{};
        decltype(m_NextRumor) NextRumor{};
        decltype(m_NextExecution) NextExecution{};
        decltype(m_PK) PK{};
        NLOHMANN_DEFINE_TYPE_INTRUSIVE(SavedProgress,
                                       Time,
                                       Accumulator,
                                       Economies,
                                       Societies,
                                       Outposts,
                                       Enemies,
                                       CarrierPosts,
                                       NextCarrierPost,
                                       NextWorldSimulation,
                                       NextMigrationReview,
                                       RumorCursor,
                                       Events,
                                       WorldEvents,
                                       EventCounts,
                                       Conduct,
                                       UnlawfulConflicts,
                                       NextWorldEvent,
                                       NextRumor,
                                       NextExecution,
                                       PK)
    };

    SavedProgress CaptureProgress() const;
    void RestoreProgress(SavedProgress state, const std::map<ActorId, ActorId>& ids);
};
