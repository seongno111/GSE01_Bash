#pragma once
#include <cstddef>
#include <string>
#include <vector>

namespace Quests
{
    inline constexpr int HuntCount = 12;
    enum class Status
    {
        Available,
        Active,
        Ready,
        Claimed
    };

    struct Progress
    {
        std::string village;
        std::string outpost;
        Status status = Status::Available;
        int kills = 0;
    };

    struct Reward
    {
        int relics = 0;
        int purificationStones = 0;
        int shards = 0;
        int gold = 0;
        int potions = 0;
        int experience = 0;
    };

    struct Definition
    {
        const char* village;
        const char* title;
        Reward reward;
    };

    const Definition& ForVillage(size_t village);
    int NearestOutpost(size_t village);
    int OutpostIndex(const std::string& id);
    const char* StatusName(Status status);
    std::string RewardText(size_t village);
    void Validate(const std::vector<Progress>& progress);

    // Persistent objective state only. Rendering and rewards belong to the game owner.
    class Journal
    {
    public:

        Journal();
        const std::vector<Progress>& Entries() const;
        const Progress& At(size_t village) const;
        int Target(size_t village) const;
        bool Accept(size_t village);
        bool Claim(size_t village);
        void CreditKill(int outpost);
        void Restore(const std::vector<Progress>& progress);

    private:

        std::vector<Progress> m_Progress;
    };
} // namespace Quests
