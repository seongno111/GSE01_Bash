#pragma once
#include "Actor.h"
#include "Renderer.h"
#include "UnitAnimation.h"
#include "MonsterDefinitions.h"
#include "WorldTerrain.h"

class Prototype;

struct WorldTileData
{
    std::int64_t x;
    std::int64_t y;
    float taint;
    unsigned variant;
    int prop;
    bool road;
};

enum class LootType
{
    Upgrade,
    Healing,
    Essence,
    Purification,
    Magnet
};

class GameActor : public Actor
{
public:

    GameActor(Prototype& game, const std::string& name, TickGroup tick, ActorLayer layer);
    bool InView() const override;
    UnitSpritePose SpritePose() const;
    void RecordMovement(double dx, double dy);
    void UpdateVisual(float dt) override;
    void AimAttackAnimation(double directionX, double directionY);
    void StunFor(float seconds);
    bool IsStunned() const;
    void BeginAttackAnimation(double directionX,
                              double directionY,
                              float duration,
                              bool lockHeading = false);
    virtual void ResetAnimation();
    std::string MovementClip(const std::string& prefix, bool running = false) const;

    float ModelYaw() const
    {
        return m_ModelYaw;
    }

    bool DrawModel(Renderer& renderer,
                   const std::string& binding,
                   const std::function<Models::ModelInstance()>& factory,
                   const std::string& clip,
                   float normalizedTime = -1,
                   Color tint = Color(),
                   float fadeSeconds = .12f,
                   const char* preferredClip = nullptr,
                   float fallbackYaw = 0);

protected:

    virtual WorldPoint RenderPosition() const
    {
        return WorldPosition();
    }

    void CancelAttackAnimation();
    virtual const Models::Pose& ModelRenderPose(const Models::ModelInstance& model,
                                                const Models::Pose& pose);
    Prototype& m_Game;

private:

    float m_WalkCycle = 0;
    float m_TravelWindow = 0;
    float m_TravelDistance = 0;
    float m_TargetSpeed = 0;
    float m_VisualSpeed = 0;
    float m_LocomotionWeight = 0;
    float m_LastMovementTime = -1;
    float m_AttackAnimationStart = -1;
    float m_AttackAnimationDuration = 0;
    bool m_FacingLeft = false;
    bool m_AttackFacingLeft = false;
    double m_HeadingTravelX = 0;
    double m_HeadingTravelY = 0;
    float m_ModelYaw = 0;
    float m_TargetModelYaw = 0;
    float m_AttackModelYaw = 0;
    bool m_LockAttackHeading = false;
    float m_StunnedUntil = 0;
    std::string m_ModelBinding;
    Models::ModelInstance m_Model;
    std::unique_ptr<Models::AnimationPlayer> m_ModelAnimation;
    std::vector<Models::AnimationEvent> m_ModelEvents;
    float m_ModelLastDraw = -1;
    bool m_ModelStarted = false;
};

class PlayerActor final : public GameActor
{
public:

    explicit PlayerActor(Prototype& game);
    void Update(float dt) override;
    void Draw(Renderer& renderer) override;
    void ResetAnimation() override;
    bool CanUseWeapons() const;
    void CancelAttacks();

    struct SkillCast
    {
        float startedAt = -1;
        float duration = 0;
        std::vector<float> contacts;
        const char* clip = nullptr;
        size_t nextHit = 0;
        ActorId target = InvalidActor;
        WorldPoint center;
        double yaw = 0;
        float damage = 0;
        float vfxIntensity = 1;
    };

    SkillCast skillCast;
    float skillCooldown = 0;
    const Models::HeroAttackVisual* weaponAttack = nullptr;
    float weaponAttackStart = -1;
    float weaponAttackDuration = 0;
    float attackReleaseAt = -1;
    ActorId attackTarget = InvalidActor;
    int attackWeapon = -1;
    bool attackMutant = false;
    size_t nextAttack = 0;
    float attackDamage = 0;
    float attackVfxIntensity = 1;
    int level = 1;
    int experience = 0;
    int shards = 0;
    int weaponRank = 0;
    int weapon = 0;
    int purificationStones = 0;
    int potions = 2;
    int gold = 35;
    int corruption = 0;
    int deaths = 0;
    int relics = 1;
    float magnetTime = 0;
    float shotCooldown = 0;
    float range = 6;
    float health = 100;
    float hitCooldown = 0;
    float attack = 0;
    bool autoFire = false;
    bool walking = false;
    bool running = false;

private:

    bool WantsToRun() const;
    float UpdateBackCarry(float dt, bool sprint);
    const Models::Pose& ModelRenderPose(const Models::ModelInstance& model,
                                        const Models::Pose& pose) override;
    const Models::Pose& FallbackBackCarryPose(const Models::ModelInstance& model,
                                              const Models::Pose& pose);

    enum class CarryPhase
    {
        Ready,
        Stowing,
        Running,
        Drawing
    };

    CarryPhase m_CarryPhase = CarryPhase::Ready;
    float m_CarryTime = 0;
    float m_CarryRunTime = 0;
    int m_CarryWeapon = -1;
    float m_SprintElapsed = 0;
    float m_SprintStartScale = 0;
    float m_LastMoveScale = 0;
    bool m_SprintRequested = false;

    struct CarryBlend
    {
        std::shared_ptr<const Models::Asset> asset;
        Models::Pose displayed;
        Models::Pose from;
        Models::Pose composed;
        Models::Pose gait;
        CarryPhase phase = CarryPhase::Ready;
        int weapon = -1;
        float startedAt = -1;
        bool moving = false;
    };

    CarryBlend m_CarryBlend;

    struct BackCarry
    {
        std::shared_ptr<const Models::Asset> asset;
        int weapon = -1;
        int chest = -1;
        int bone = -1;
        Models::Matrix mount = Models::Identity();
        Models::Pose pose;
        std::vector<int> children;
        std::vector<int> arrows;
    };

    BackCarry m_BackCarry;
};

class EnemyActor : public GameActor
{
public:

    explicit EnemyActor(Prototype& game, int tier = 0);
    EnemyActor(Prototype& game, MonsterKind kind);
    void Update(float dt) override;
    void Draw(Renderer& renderer) override;
    void DrawOverlay(Renderer& renderer) override;

    const MonsterDefinition& Definition() const
    {
        return MonsterStats(kind);
    }

    bool UsesMonsterTactics() const
    {
        return kind >= MonsterKind::AshWolf;
    }

    bool CommittingAttack() const
    {
        return attackWindup > 0 || burstWindup > 0 || specialWindup > 0 || chargeRemaining > 0;
    }

    float ReceiveDamage(float amount, ActorId attacker = InvalidActor);
    void ApplyLevelScaling(int playerLevel);
    float Armor() const;
    void PromoteOutpostBoss(MonsterKind species);
    float SpecialPower() const;
    void ResetCombat();
    bool UpdateMonsterTactics(float dt, Actor* target, bool forcedReturn);
    void ResolveMonsterSpecial();
    void DamageInArea(WorldPoint center, float radius, float amount);
    void ShootMonsterProjectile(const Actor& target, int count, float spread, float amount);
    bool DrawSpeciesModel(Renderer& renderer);

    MonsterKind kind = MonsterKind::WitheredHollow;
    int scalingLevel = 1;
    MonsterState state = MonsterState::Patrol;
    float specialCooldown = 0;
    float specialWindup = 0;
    float guardRemaining = 0;
    float chargeRemaining = 0;
    bool chargeHit = false;
    bool enraged = false;
    bool specialRecovery = false;
    float wardEndedAt = -100;
    float visualTimerSampleAt = 0;
    int packNearby = 1;
    double lastHurtTime = -100;
    double nextPackScan = 0;
    double alertUntil = 0;
    ActorId alertTarget = InvalidActor;
    ActorId supportTarget = InvalidActor;
    WorldPoint specialAim;
    WorldPoint chargeDirection;

    bool HasOverlay() const override
    {
        return true;
    }

    double homeX = 0;
    double homeY = 0;
    float health = 0;
    float maxHealth = 0;
    float damage = 0;
    float speed = 0;
    float respawn = 0;
    float attackWindup = 0;
    float recovery = 0;
    int experience = 0;
    int tier = 0;
    bool alive = true;
    float burstCooldown = 5;
    float burstWindup = 0;
    ActorId combatTarget = InvalidActor;
    int outpost = -1;
    int raidVillage = -1;
    bool returningHome = false;
    float patrolRadius = 6;
    double raidUntil = 0;
    double nextTargetScan = 0;
    double nextRoute = 0;
    WorldPoint routeTarget;
    std::vector<WorldPoint> route;
    size_t routeIndex = 0;
};

class EchoActor final : public GameActor
{
public:

    EchoActor(Prototype& game,
              std::uint64_t number,
              double x,
              double y,
              int corruption,
              float health,
              bool alive,
              float maxHealth,
              float damage,
              int level,
              int weapon = -1);
    void Update(float dt) override;
    void Draw(Renderer& renderer) override;
    void DrawOverlay(Renderer& renderer) override;

    bool HasOverlay() const override
    {
        return true;
    }

    std::uint64_t id;
    int corruption;
    float health;
    bool alive;
    float maxHealth;
    float damage;
    int level;
    int weapon;
};

class ProjectileActor final : public GameActor
{
public:

    ProjectileActor(Prototype& game,
                    double x,
                    double y,
                    double directionX,
                    double directionY,
                    float damage,
                    float remaining,
                    bool hostile = false);
    void Update(float dt) override;
    void Draw(Renderer& renderer) override;
    double directionX;
    double directionY;
    float damage;
    float remaining;
    bool alive = true;
    bool hostile;
    bool allowPK = false;
    bool arrow = false;
    // Snapshot at launch so purification cannot recolor an in-flight attack.
    bool corruptedVfx = false;
    bool bossVfx = false;
    float fireVfxIntensity = 1;
    float fireTrailTime = 0;
    unsigned fireTrailSamples = 0;
    ActorId source = InvalidActor;
    float travelSpeed = 4.2f;
    Color tint = Color(1, .19f, .12f);
};

class LootActor final : public GameActor
{
public:

    LootActor(Prototype& game, double x, double y, int amount, LootType type);
    void Update(float dt) override;
    void Draw(Renderer& renderer) override;
    int amount;
    LootType type;
    float remaining = 60;
};

class CombatTextActor final : public GameActor
{
public:

    CombatTextActor(Prototype& game, double x, double y, std::string text, Color color);
    void Update(float dt) override;
    void Draw(Renderer& renderer) override;
    std::string text;
    Color color;
    float remaining = 1.1f;
};

class WorldChunkActor final : public GameActor
{
public:

    WorldChunkActor(Prototype& game, Terrain::ChunkPlan plan, std::array<WorldTileData, 64> tiles);
    bool InView() const override;
    void Draw(Renderer& renderer) override;

private:

    Terrain::ChunkPlan m_Plan;
    std::array<WorldTileData, 64> m_Tiles;
};

class TerrainPropActor final : public GameActor
{
public:

    TerrainPropActor(Prototype& game, Terrain::Prop prop);
    void Draw(Renderer& renderer) override;
    double ColliderRadius() const override;

private:

    Terrain::Prop m_Prop;
};

class TerrainActor final : public GameActor
{
public:

    TerrainActor(Prototype& game, WorldTileData tile);
    void Draw(Renderer& renderer) override;

private:

    WorldTileData m_Tile;
};

class PropActor final : public GameActor
{
public:

    PropActor(Prototype& game, int kind, unsigned seed = 0);
    void Draw(Renderer& renderer) override;
    double ColliderRadius() const override;

private:

    int m_Kind;
    unsigned m_Seed;
    Models::ModelInstance m_PropModel;
    bool m_PropModelChecked = false;
    float m_PropModelScale = 1;
    float m_PropModelYaw = 0;
};

// Decorative open portal; existing road/collision rules remain authoritative.
class VillageGateActor final : public GameActor
{
public:

    VillageGateActor(Prototype& game, const std::string& village, float yaw);
    void Draw(Renderer& renderer) override;

private:

    std::string m_Village;
    float m_Yaw = 0;
    Models::BuildingVisual m_Visual;
    bool m_Checked = false;
};

class AtmosphereActor final : public GameActor
{
public:

    AtmosphereActor(Prototype& game, bool ash, int index);
    void Draw(Renderer& renderer) override;

    bool InView() const override
    {
        return true;
    }

private:

    bool m_Ash;
    int m_Index;
};

class RangeIndicatorActor final : public GameActor
{
public:

    explicit RangeIndicatorActor(Prototype& game);
    void Draw(Renderer& renderer) override;
};

class HUDActor final : public GameActor
{
public:

    explicit HUDActor(Prototype& game);
    void Draw(Renderer& renderer) override;

    bool InView() const override
    {
        return true;
    }
};
