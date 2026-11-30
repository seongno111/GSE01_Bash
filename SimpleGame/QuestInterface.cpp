#include "stdafx.h"
#include "Prototype.h"
#include "Villages.h"
#include "Outposts.h"
#include "GameRules.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <limits>

using namespace GameRules;

namespace
{
    struct BoardLayout
    {
        float scale;
        float x;
        float y;
    };

    BoardLayout Layout(int width, int height)
    {
        const float scale =
            (std::max)(.2f, (std::min)({(width - 32) / 720.0f, (height - 32) / 420.0f, 1.0f}));
        return {scale, (width - 720 * scale) * .5f, (height - 420 * scale) * .5f};
    }

    void FitText(Renderer& r,
                 float x,
                 float y,
                 const std::string& text,
                 Color color,
                 float scale,
                 float width)
    {
        while (scale > .65f && r.TextWidth(text, scale) > width)
        {
            scale -= .05f;
        }
        r.Text(x, y, text, color, scale);
    }
} // namespace

int Prototype::NearQuestVillage() const
{
    if (m_Player.health <= 0 || !m_Player.EnabledInHierarchy())
    {
        return -1;
    }
    const auto player = m_Player.WorldPosition();
    for (size_t i = 0; i < Villages.size(); ++i)
    {
        const auto anchor = VillageMainBuilding(i);
        const auto center = Villages[i].center;
        const double building = Distance(player.x - anchor.x, player.y - anchor.y);
        // Prefer the shrine fire when it is closer, so E cleansing remains accessible.
        if (building <= 3.6 && building <= Distance(player.x - center.x, player.y - center.y))
        {
            return int(i);
        }
    }
    return -1;
}

int Prototype::TrackedQuest() const
{
    const auto& entries = m_Quests.Entries();
    const auto active = [&](size_t i)
    {
        return entries[i].status == Quests::Status::Active
               || entries[i].status == Quests::Status::Ready;
    };
    if (m_TrackedQuest >= 0 && size_t(m_TrackedQuest) < entries.size()
        && active(size_t(m_TrackedQuest)))
    {
        return m_TrackedQuest;
    }
    for (const auto status : {Quests::Status::Ready, Quests::Status::Active})
    {
        for (size_t i = 0; i < entries.size(); ++i)
        {
            if (entries[i].status == status)
            {
                return int(i);
            }
        }
    }
    return -1;
}

void Prototype::OpenQuestBoard(size_t village)
{
    if (NearQuestVillage() != int(village))
    {
        return;
    }
    CloseWorldMap();
    CloseWeaponShop();
    CancelMapTravel();
    m_Player.ResetAnimation();
    m_QuestVillage = int(village);
    m_QuestFeedback.clear();
}

bool Prototype::CloseQuestBoard()
{
    const bool open = m_QuestVillage >= 0;
    m_QuestVillage = -1;
    m_QuestFeedback.clear();
    return open;
}

void Prototype::RecordQuestKill(int outpost)
{
    if (outpost < 0 || size_t(outpost) >= Outposts.size())
    {
        return;
    }
    std::array<int, Villages.size()> before{};
    for (size_t i = 0; i < before.size(); ++i)
    {
        before[i] = m_Quests.At(i).kills;
    }
    m_Quests.CreditKill(outpost);
    for (size_t i = 0; i < before.size(); ++i)
    {
        const auto& entry = m_Quests.At(i);
        if (entry.kills == before[i])
        {
            continue;
        }
        std::cout << "[Quest] progress village=" << entry.village << " outpost=" << entry.outpost
                  << " kills=" << entry.kills << '/' << Quests::HuntCount << '\n';
        if (entry.status == Quests::Status::Ready)
        {
            m_TrackedQuest = int(i);
            Notice(std::string(Villages[i].name)
                   + " 토벌 의뢰 완료! 중심 건물에서 [E]로 보고하세요.");
        }
    }
}

void Prototype::ClaimQuestReward(size_t village)
{
    if (NearQuestVillage() != int(village) || m_Quests.At(village).status != Quests::Status::Ready)
    {
        return;
    }
    const auto& reward = Quests::ForVillage(village).reward;
    const auto fits = [](int current, int amount)
    {
        return current <= (std::numeric_limits<int>::max)() - amount;
    };
    if (!fits(m_Player.relics, reward.relics)
        || !fits(m_Player.purificationStones, reward.purificationStones)
        || !fits(m_Player.shards, reward.shards) || !fits(m_Player.gold, reward.gold)
        || !fits(m_Player.potions, reward.potions) || !fits(m_Player.experience, reward.experience))
    {
        m_QuestFeedback = "소지량 한도로 보상을 받을 수 없습니다.";
        Notice(m_QuestFeedback);
        return;
    }
    if (!m_Quests.Claim(village))
    {
        return;
    }
    m_Player.relics += reward.relics;
    m_Player.purificationStones += reward.purificationStones;
    m_Player.shards += reward.shards;
    m_Player.gold += reward.gold;
    m_Player.potions += reward.potions;
    AddExperience(reward.experience);
    m_TrackedQuest = -1;
    m_QuestFeedback = "보상을 받았습니다: " + Quests::RewardText(village);
    Notice(std::string(Villages[village].name) + " 의뢰 보상: " + Quests::RewardText(village));
    std::cout << "[Quest] claimed village=" << Villages[village].id
              << " reward=" << Quests::RewardText(village) << '\n';
}

void Prototype::QuestBoardClick(float x, float y)
{
    if (m_QuestVillage < 0)
    {
        return;
    }
    const size_t village = size_t(m_QuestVillage);
    if (NearQuestVillage() != int(village))
    {
        CloseQuestBoard();
        return;
    }
    const auto layout = Layout(m_Width, m_Height);
    x = (x - layout.x) / layout.scale;
    y = (y - layout.y) / layout.scale;
    if (x >= 610 && x <= 705 && y >= 15 && y <= 55)
    {
        CloseQuestBoard();
        return;
    }
    if (x < 35 || x > 685 || y < 320 || y > 375)
    {
        return;
    }
    const auto status = m_Quests.At(village).status;
    if (status == Quests::Status::Available && m_Quests.Accept(village))
    {
        m_TrackedQuest = int(village);
        m_QuestFeedback = "의뢰를 수주했습니다. 지도에서 목표를 확인하세요.";
        Notice("토벌 의뢰를 수주했습니다. [M] 지도에 목표 거점이 표시됩니다.");
        std::cout << "[Quest] accepted village=" << Villages[village].id
                  << " outpost=" << m_Quests.At(village).outpost
                  << " required=" << Quests::HuntCount << '\n';
    }
    else if (status == Quests::Status::Ready)
    {
        ClaimQuestReward(village);
    }
    else if (status == Quests::Status::Active)
    {
        m_TrackedQuest = int(village);
        const int target = m_Quests.Target(village);
        CloseQuestBoard();
        OpenWorldMap();
        if (target >= 0)
        {
            m_MapCenter = Outposts[size_t(target)].center;
        }
    }
}

void Prototype::DrawQuestInterface(Renderer& r)
{
    const bool modal = m_QuestVillage >= 0;
    if (!m_WorldMapOpen && !m_WeaponShopOpen)
    {
        const int near = NearQuestVillage();
        if (near >= 0 && !modal)
        {
            const auto p = Project(m_Player.WorldX(), m_Player.WorldY());
            FitText(r,
                    p.x + 18,
                    p.y - 75 * m_Zoom,
                    "[E] 마을 중심 건물 · 토벌 의뢰",
                    Gold,
                    1.05f,
                    float(m_Width) - p.x - 28);
        }
        const int tracked = TrackedQuest();
        if (tracked >= 0 && !modal)
        {
            const size_t village = size_t(tracked);
            const auto& entry = m_Quests.At(village);
            const int target = m_Quests.Target(village);
            const bool ready = entry.status == Quests::Status::Ready;
            const float width = (std::min)(390.0f, float(m_Width) - 48);
            const float x = (m_Width - width) * .5f;
            r.Rect(x, 116, width, 66, Color(.025f, .035f, .042f, .88f));
            FitText(r,
                    x + 12,
                    124,
                    std::string(Villages[village].name) + " · 토벌 의뢰",
                    ready ? ExperienceColor : Gold,
                    1.1f,
                    width - 24);
            const std::string line =
                ready ? "토벌 완료 · 발주 마을 중심 건물에서 [E] 보고"
                      : std::string(target >= 0 ? Outposts[size_t(target)].name : "목표 없음")
                            + " · " + std::to_string(entry.kills) + "/"
                            + std::to_string(Quests::HuntCount) + " · [M] 지도";
            FitText(r, x + 12, 151, line, Paper, 1.0f, width - 24);
        }
    }
    if (!modal)
    {
        return;
    }
    const size_t village = size_t(m_QuestVillage);
    const auto& town = Villages[village];
    const auto& entry = m_Quests.At(village);
    const int target = m_Quests.Target(village);
    const auto layout = Layout(m_Width, m_Height);
    const float s = layout.scale;
    const auto text =
        [&](float x, float y, const std::string& line, Color color = Paper, float size = 1.2f)
    {
        FitText(r, layout.x + x * s, layout.y + y * s, line, color, size * s, 650 * s);
    };
    r.Rect(0, 0, float(m_Width), float(m_Height), Color(.01f, .015f, .02f, .92f));
    r.Rect(layout.x, layout.y, 720 * s, 420 * s, Color(.06f, .07f, .075f));
    text(30, 23, std::string(town.name) + " · 마을 의뢰", Gold, 1.8f);
    text(620, 27, "닫기", Paper, 1.0f);
    text(35, 75, Quests::ForVillage(village).title, Gold, 1.5f);
    text(35, 112, std::string("마을의 가치 · ") + town.culture, Muted);
    text(35,
         151,
         std::string("목표 · ") + (target >= 0 ? Outposts[size_t(target)].name : "거점 없음"));
    text(35,
         181,
         "가장 가까운 적 거점 소속 몬스터 " + std::to_string(Quests::HuntCount) + "마리 토벌");
    text(35, 213, "수주 후 직접 처치한 몬스터만 집계 · 순찰대와 습격대도 포함", Muted, 1.0f);
    text(35, 247, "보상 · " + Quests::RewardText(village), Gold);
    text(35,
         282,
         std::string(Quests::StatusName(entry.status)) + " · " + std::to_string(entry.kills) + "/"
             + std::to_string(Quests::HuntCount),
         entry.status == Quests::Status::Ready ? ExperienceColor : Paper);
    if (!m_QuestFeedback.empty())
    {
        text(35, 304, m_QuestFeedback, Gold, .9f);
    }
    const bool claimed = entry.status == Quests::Status::Claimed;
    r.Rect(layout.x + 35 * s,
           layout.y + 320 * s,
           650 * s,
           55 * s,
           claimed ? Color(.13f, .15f, .15f) : Color(.31f, .23f, .12f));
    const char* action = entry.status == Quests::Status::Available ? "의뢰 수주"
                         : entry.status == Quests::Status::Active  ? "지도에서 목표 보기"
                         : entry.status == Quests::Status::Ready   ? "보고하고 보상 받기"
                                                                   : "완료한 의뢰 · 보상 수령함";
    text(55, 336, action, claimed ? Muted : Gold, 1.3f);
    text(35,
         391,
         "[E / ESC] 닫기 · 마을별 1회 의뢰 · 여러 마을의 의뢰를 함께 수행할 수 있습니다.",
         Muted,
         .95f);
}
