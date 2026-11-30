#include "stdafx.h"
#include "Quests.h"
#include "Villages.h"
#include "Outposts.h"
#include <array>
#include <limits>
#include <set>
#include <stdexcept>

namespace Quests
{
    namespace
    {
        // Rewards: relics, purification stones, shards, gold, potions, experience.
        constexpr std::array<Definition, 6> Definitions = {
            {{"cathedral", "성당의 자비", {1, 0, 0, 0, 2, 0}},
             {"dawn", "새벽의 정화", {0, 3, 0, 0, 2, 0}},
             {"iron", "철벽의 방위", {0, 0, 9, 40, 0, 0}},
             {"market", "교역로의 안전", {0, 0, 0, 200, 0, 0}},
             {"seekers", "잿빛의 탐구", {0, 1, 0, 0, 0, 240}},
             {"outlaws", "검은 이빨의 전리품", {0, 0, 6, 100, 0, 0}}}};
        static_assert(Definitions.size() == Villages.size(), "Every village needs a quest reward");

        int VillageIndex(const std::string& id)
        {
            for (size_t i = 0; i < Villages.size(); ++i)
            {
                if (id == Villages[i].id)
                {
                    return int(i);
                }
            }
            return -1;
        }
    } // namespace

    const Definition& ForVillage(size_t village)
    {
        const auto& result = Definitions.at(village);
        if (std::string(result.village) != Villages.at(village).id)
        {
            throw std::logic_error("Village and quest definitions do not match");
        }
        return result;
    }

    int NearestOutpost(size_t village)
    {
        const auto origin = Villages.at(village).center;
        double closest = (std::numeric_limits<double>::max)();
        int result = -1;
        for (size_t i = 0; i < Outposts.size(); ++i)
        {
            const auto target = Outposts[i].center;
            const double dx = target.x - origin.x;
            const double dy = target.y - origin.y;
            const double distance = dx * dx + dy * dy;
            if (distance < closest)
            {
                closest = distance;
                result = int(i);
            }
        }
        return result;
    }

    int OutpostIndex(const std::string& id)
    {
        for (size_t i = 0; i < Outposts.size(); ++i)
        {
            if (id == Outposts[i].id)
            {
                return int(i);
            }
        }
        return -1;
    }

    const char* StatusName(Status status)
    {
        switch (status)
        {
        case Status::Available:
            return "수주 가능";
        case Status::Active:
            return "토벌 진행 중";
        case Status::Ready:
            return "보고 및 보상 수령 가능";
        case Status::Claimed:
            return "완료 · 보상 수령함";
        }
        return "알 수 없음";
    }

    std::string RewardText(size_t village)
    {
        const auto& reward = ForVillage(village).reward;
        std::string text;
        const auto add = [&](const char* name, int count)
        {
            if (count > 0)
            {
                if (!text.empty())
                {
                    text += " · ";
                }
                text += std::string(name) + " " + std::to_string(count);
            }
        };
        add("성물", reward.relics);
        add("정화석", reward.purificationStones);
        add("강화 파편", reward.shards);
        add("금화", reward.gold);
        add("회복약", reward.potions);
        add("경험치", reward.experience);
        return text;
    }

    void Validate(const std::vector<Progress>& progress)
    {
        if (progress.size() > Villages.size())
        {
            throw std::runtime_error("Too many saved village quests");
        }
        std::set<std::string> villages;
        for (const auto& entry : progress)
        {
            const int status = int(entry.status);
            const bool available = entry.status == Status::Available;
            const bool finished = entry.status == Status::Ready || entry.status == Status::Claimed;
            if (VillageIndex(entry.village) < 0 || !villages.insert(entry.village).second
                || status < int(Status::Available) || status > int(Status::Claimed)
                || entry.kills < 0 || entry.kills > HuntCount
                || (available && (entry.kills != 0 || !entry.outpost.empty()))
                || (!available && OutpostIndex(entry.outpost) < 0)
                || (finished && entry.kills != HuntCount)
                || (entry.status == Status::Active && entry.kills >= HuntCount))
            {
                throw std::runtime_error("Invalid saved village quest");
            }
        }
    }

    Journal::Journal()
    {
        for (const auto& village : Villages)
        {
            m_Progress.push_back({village.id, {}, Status::Available, 0});
        }
    }

    const std::vector<Progress>& Journal::Entries() const
    {
        return m_Progress;
    }

    const Progress& Journal::At(size_t village) const
    {
        return m_Progress.at(village);
    }

    int Journal::Target(size_t village) const
    {
        const auto& entry = At(village);
        return entry.status == Status::Available ? NearestOutpost(village)
                                                 : OutpostIndex(entry.outpost);
    }

    bool Journal::Accept(size_t village)
    {
        auto& entry = m_Progress.at(village);
        if (entry.status != Status::Available)
        {
            return false;
        }
        const int target = NearestOutpost(village);
        if (target < 0)
        {
            return false;
        }
        entry.outpost = Outposts[size_t(target)].id;
        entry.kills = 0;
        entry.status = Status::Active;
        return true;
    }

    bool Journal::Claim(size_t village)
    {
        auto& entry = m_Progress.at(village);
        if (entry.status != Status::Ready)
        {
            return false;
        }
        entry.status = Status::Claimed;
        return true;
    }

    void Journal::CreditKill(int outpost)
    {
        if (outpost < 0 || size_t(outpost) >= Outposts.size())
        {
            return;
        }
        for (auto& entry : m_Progress)
        {
            if (entry.status == Status::Active && entry.outpost == Outposts[size_t(outpost)].id)
            {
                ++entry.kills;
                if (entry.kills == HuntCount)
                {
                    entry.status = Status::Ready;
                }
            }
        }
    }

    void Journal::Restore(const std::vector<Progress>& progress)
    {
        Validate(progress);
        *this = Journal();
        for (const auto& entry : progress)
        {
            m_Progress.at(size_t(VillageIndex(entry.village))) = entry;
        }
    }
} // namespace Quests
