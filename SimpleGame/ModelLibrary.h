#pragma once

#include "ModelAsset.h"
#include <map>

struct HeroWeapon;
enum class MonsterKind;

namespace Terrain
{
    struct Catalog;
}

namespace Models
{
    struct ModelInstance
    {
        std::shared_ptr<const Asset> asset;
        std::vector<int> nodes;

        explicit operator bool() const
        {
            return asset && !nodes.empty();
        }
    };

    struct ActionVisual
    {
        std::string prepare;
        std::string approach;
        std::string perform;
        std::string recover;
        std::string enter;
        std::string exit;
        std::map<int, std::string> performByRole;
        float blendSeconds = .12f;
        int handEquipment = -1;
        bool overridesHand = false;
        bool visualEventsOnly = false;
    };

    struct BuildingVisual
    {
        ModelInstance model;
        float scale = 1;
    };

    struct MonsterVisual
    {
        ModelInstance model;
        std::string idle;
        std::string walk;
        std::string run;
        std::string attack;
        std::string prepare;
        std::string active;
        std::string recover;
        std::string special;
        float height = 0;
    };

    struct HeroAttackStage
    {
        std::string clip;
        float duration = 0;
        float clipDuration = 0;
    };

    struct HeroAttackVisual
    {
        std::vector<HeroAttackStage> stages;
        float duration = 0;
        float contact = 0;
    };

    struct HeroWeaponVisual
    {
        std::string prefix;
        std::vector<HeroAttackVisual> attacks;
        HeroAttackVisual cancel;
        float cancelAfter = 0;
    };

    struct HeroBackCarryVisual
    {
        struct SpeedKey
        {
            float time = 0;
            float weight = 0;
        };

        ModelInstance model;
        std::string stow;
        std::string run;
        std::string startPose;
        float duration = 0;
        float runDuration = 0;
        float movementStart = 0;
        float movementFullSpeed = .3f;
        float blendSeconds = .12f;
        std::vector<SpeedKey> movementCurve;
        std::vector<int> lowerBody;
        int walk = -1;
        int idle = -1;

        float MovementWeight(float seconds) const;
    };

    // Main-thread resource service. File I/O happens on load/reload, never on animation advance.
    class ModelLibrary
    {
    public:

        bool Initialize(const std::filesystem::path& modelingRoot = {});

        bool Ready() const
        {
            return static_cast<bool>(m_NpcParts);
        }

        int SchemaVersion() const
        {
            return m_Schema;
        }

        const std::filesystem::path& PackagePath() const
        {
            return m_Package;
        }

        ModelInstance Npc(std::uint64_t id, int role, int action = -1) const;

        ModelInstance Arrow() const
        {
            return m_Arrow;
        }

        ModelInstance Player(int role = 2) const;
        ModelInstance HeroWeaponModel(const std::string& key, bool equipped) const;
        const HeroWeaponVisual* HeroWeaponActions(const std::string& key) const;
        const HeroBackCarryVisual* HeroBackCarry(const std::string& key) const;
        const Animation* HeroWeaponSkill(const HeroWeapon& weapon) const;
        const ModelInstance* CorruptedHero(const std::string& key) const;
        ModelInstance Monster(int index) const;
        const MonsterVisual* MonsterSpecies(const std::string& modelKey) const;
        ModelInstance Prop(int propIndex) const;
        ModelInstance GameProp(int gameKind) const;
        BuildingVisual
        VillageProp(const std::string& village, int gameKind, unsigned variant) const;
        BuildingVisual VillageGate(const std::string& village) const;

        const Terrain::Catalog* WorldChunks() const
        {
            return m_WorldChunks.get();
        }

        const ActionVisual* NpcAction(int action) const;
        std::string MonsterClip(int index, const std::string& state) const;
        std::shared_ptr<const Asset> Load(const std::filesystem::path& path);

    private:

        struct Appearance
        {
            int role = 0;
            std::vector<int> parts;
        };

        bool LoadPackage(const std::filesystem::path& path);
        void LoadVillageBuildings(const std::filesystem::path& path);
        void LoadMonsterSpecies(const std::filesystem::path& path,
                                const char* catalogFile,
                                MonsterKind first,
                                MonsterKind last);
        void LoadWorldChunks(const std::filesystem::path& path);
        ModelInstance Assemble(const Appearance& appearance, int action = -1) const;
        std::shared_ptr<Asset> ReadCached(const std::filesystem::path& path);
        int m_Schema = 0;
        std::filesystem::path m_Package;
        std::shared_ptr<const Asset> m_NpcParts;
        std::shared_ptr<const Asset> m_Props;
        void LoadHeroWeapons(const std::filesystem::path& folder);
        void LoadHeroWeaponAnimations(const std::filesystem::path& folder);
        void LoadHeroBackCarry(const std::filesystem::path& folder);
        void LoadCorruptedHero(const std::filesystem::path& folder);
        std::map<std::string, ModelInstance> m_CorruptedHeroes;
        std::map<std::string, HeroWeaponVisual> m_HeroWeaponActions;
        std::map<std::string, HeroBackCarryVisual> m_HeroBackCarry;
        ModelInstance m_Hero;
        ModelInstance m_Arrow;
        std::map<std::string, ModelInstance> m_WeaponPreviews;
        std::map<std::string, ModelInstance> m_EquippedHeroes;
        std::shared_ptr<const Terrain::Catalog> m_WorldChunks;
        std::map<std::filesystem::path, std::shared_ptr<Asset>> m_Cache;
        std::map<std::pair<int, int>, int> m_PartNodes;
        std::map<std::string, int> m_Slots;
        std::map<int, std::pair<bool, bool>> m_Headgear;
        std::map<int, std::vector<Appearance>> m_Presets;
        std::map<std::uint64_t, Appearance> m_Appearances;
        std::map<int, int> m_Weapons;
        std::map<int, int> m_PropNodes;
        std::map<int, int> m_GameProps;
        std::map<std::pair<std::string, int>, std::vector<BuildingVisual>> m_VillageProps;
        std::map<std::string, BuildingVisual> m_VillageGates;
        std::map<int, ModelInstance> m_Monsters;
        std::map<std::string, MonsterVisual> m_MonsterSpecies;
        std::map<int, ActionVisual> m_Actions;
        std::map<std::pair<int, std::string>, std::string> m_MonsterClips;
        size_t m_CacheHits = 0;
    };
} // namespace Models
