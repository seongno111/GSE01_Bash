#include "stdafx.h"
#include "Prototype.h"
#include "GameRules.h"
#include "NpcWorld.h"

#include <algorithm>
#include <cmath>

using namespace GameRules;

ProjectileActor::ProjectileActor(Prototype& game,
                                 double x,
                                 double y,
                                 double directionX,
                                 double directionY,
                                 float damage,
                                 float remaining,
                                 bool hostile)
    : GameActor(game, "Projectile", TickGroup::Projectile, ActorLayer::Effects),
      directionX(directionX),
      directionY(directionY),
      damage(damage),
      remaining(remaining),
      hostile(hostile)
{
    SetLocalPosition(x, y);
    corruptedVfx = !hostile && m_Game.Player().corruption >= MutationThreshold;
    allowPK =
        !hostile && m_Game.m_NpcWorld && m_Game.m_NpcWorld->PKEnabled() && !InsideSanctuary(x, y);
}

void ProjectileActor::Update(float dt)
{
    const auto fireTrailStart = WorldPosition();
    if (hostile)
    {
        auto& shot = *this;

        float movement = (std::min)(shot.remaining, shot.travelSpeed * dt);
        while (shot.alive && movement > 0)
        {
            const float step = (std::min)(movement, 0.08f);
            shot.TranslateWorld(shot.directionX * step, shot.directionY * step);
            shot.remaining -= step;
            movement -= step;
            if (m_Game.Blocked(shot.WorldX(), shot.WorldY()))
            {
                shot.alive = false;
            }
            else if (m_Game.m_NpcWorld
                     && m_Game.m_NpcWorld->HitByMonster(shot.WorldX(),
                                                        shot.WorldY(),
                                                        shot.damage,
                                                        shot.source))
            {
                shot.alive = false;
            }
            else if (m_Game.m_Player.EnabledInHierarchy()
                     && Length(shot.WorldX() - m_Game.m_Player.WorldX(),
                               shot.WorldY() - m_Game.m_Player.WorldY())
                            < 0.35)
            {
                shot.alive = false;
                if (m_Game.m_NpcWorld)
                {
                    const auto* owner =
                        dynamic_cast<const EnemyActor*>(m_Game.Scene().Find(shot.source));
                    m_Game.m_NpcWorld->MonsterDamage(m_Game.Player(), shot.damage, owner);
                    continue;
                }
                if (m_Game.m_Player.hitCooldown <= 0
                    && !InsideSanctuary(m_Game.m_Player.WorldX(), m_Game.m_Player.WorldY()))
                {
                    m_Game.m_Player.health -= shot.damage;
                    m_Game.m_Player.hitCooldown = 0.8f;
                    m_Game.AddCombatText(m_Game.m_Player.WorldX(),
                                         m_Game.m_Player.WorldY(),
                                         "-" + std::to_string(int(shot.damage)),
                                         Color(1, 0.35f, 0.28f));
                    if (m_Game.m_Player.health <= 0)
                    {
                        m_Game.Die();
                        return;
                    }
                }
            }
        }
        if (shot.remaining <= 0)
        {
            shot.alive = false;
        }
    }
    else
    {
        auto& projectile = *this;

        float movement = (std::min)(projectile.remaining, ProjectileSpeed * dt);
        while (projectile.alive && movement > 0)
        {
            // Short collision steps prevent passing through props or small enemies.
            const float step = (std::min)(movement, 0.08f);
            projectile.TranslateWorld(projectile.directionX * step, projectile.directionY * step);
            projectile.remaining -= step;
            movement -= step;
            if (m_Game.Blocked(projectile.WorldX(), projectile.WorldY()))
            {
                projectile.alive = false;
                break;
            }

            for (EnemyActor& enemy : m_Game.m_Enemies)
            {
                const float radius = enemy.Definition().hitRadius;
                if (enemy.alive && enemy.EnabledInHierarchy()
                    && Length(projectile.WorldX() - enemy.WorldX(),
                              projectile.WorldY() - enemy.WorldY())
                           < radius)
                {
                    const float applied =
                        enemy.ReceiveDamage(projectile.damage, m_Game.Player().Id());
                    projectile.alive = false;
                    m_Game.AddCombatText(enemy.WorldX(),
                                         enemy.WorldY(),
                                         std::to_string(int(applied)),
                                         DamageColor);
                    if (enemy.health <= 0)
                    {
                        m_Game.DefeatEnemy(enemy);
                    }
                    break;
                }
            }

            if (projectile.alive && m_Game.m_NpcWorld
                && m_Game.m_NpcWorld->HitByPlayer(projectile.WorldX(),
                                                  projectile.WorldY(),
                                                  projectile.damage,
                                                  allowPK))
            {
                projectile.alive = false;
            }

            if (!projectile.alive)
            {
                break;
            }

            for (EchoActor& echo : m_Game.m_Echoes)
            {
                if (echo.alive && echo.EnabledInHierarchy()
                    && Length(projectile.WorldX() - echo.WorldX(),
                              projectile.WorldY() - echo.WorldY())
                           < 0.45)
                {
                    echo.health -= projectile.damage;
                    projectile.alive = false;
                    m_Game.AddCombatText(echo.WorldX(),
                                         echo.WorldY(),
                                         std::to_string(int(projectile.damage)),
                                         DamageColor);
                    if (echo.health <= 0)
                    {
                        echo.alive = false;
                        if (m_Game.m_NpcWorld)
                        {
                            m_Game.m_NpcWorld->RecordWorldEvent("hunt",
                                                                "플레이어가 변이 잔재를 토벌했다",
                                                                echo.WorldPosition(),
                                                                &m_Game.m_Player,
                                                                &echo);
                        }
                        m_Game.Notice("잔재가 쓰러졌다. 그 흔적은 이 땅에 남는다.");
                    }
                    break;
                }
            }
        }

        if (projectile.remaining <= 0)
        {
            projectile.alive = false;
        }
    }
    if (!alive)
    {
        if (hostile && bossVfx)
        {
            m_Game.m_FireVfx.BossProjectile(m_Game,
                                            WorldPosition(),
                                            directionX,
                                            directionY,
                                            corruptedVfx,
                                            true);
        }
        else if (!hostile)
        {
            m_Game.m_FireVfx.Hit(WorldPosition(), .98f, .6f, corruptedVfx, fireVfxIntensity);
        }
        Destroy();
    }
    if (!hostile || bossVfx)
    {
        const float TrailInterval = hostile ? .04f : fireVfxIntensity > 1 ? .03f : .025f;
        fireTrailTime += dt;
        const int count = (std::min)(hostile ? 4 : 8, int(fireTrailTime / TrailInterval));
        if (count > 0)
        {
            fireTrailTime = std::fmod(fireTrailTime, TrailInterval);
            const auto end = WorldPosition();
            for (int i = 1; i <= count; ++i)
            {
                const double t = double(i) / count;
                const WorldPoint point{fireTrailStart.x + (end.x - fireTrailStart.x) * t,
                                       fireTrailStart.y + (end.y - fireTrailStart.y) * t};
                if (hostile)
                {
                    m_Game.m_FireVfx.BossProjectile(m_Game,
                                                    point,
                                                    directionX,
                                                    directionY,
                                                    corruptedVfx);
                }
                else
                {
                    // Every fifth sample leaves a ring at a fixed point on the flight path.
                    const bool ring = fireVfxIntensity > 1 && fireTrailSamples % 5 == 0;
                    ++fireTrailSamples;
                    m_Game.m_FireVfx.Trail(point,
                                           directionX,
                                           directionY,
                                           arrow,
                                           corruptedVfx,
                                           fireVfxIntensity,
                                           ring);
                }
            }
        }
    }
}

void ProjectileActor::Draw(Renderer& r)
{
    if (hostile)
    {
        if (bossVfx)
        {
            return; // The instanced VFX pass draws boss projectile heads.
        }
        const auto& shot = *this;

        Point p = m_Game.Project(shot.WorldX(), shot.WorldY());
        p.y -= 39 * m_Game.m_Zoom;
        r.Ellipse(p, 5 * m_Game.m_Zoom, 5 * m_Game.m_Zoom, tint.Radiance(4));
    }
    else
    {
        const auto& projectile = *this;

        Point head = m_Game.Project(projectile.WorldX(), projectile.WorldY());
        Point tail = m_Game.Project(projectile.WorldX() - projectile.directionX * 0.35,
                                    projectile.WorldY() - projectile.directionY * 0.35);
        head.y -= 39 * m_Game.m_Zoom;
        tail.y -= 39 * m_Game.m_Zoom;
        if (arrow
            && r.DrawModel(m_Game.ModelAssets().Arrow(),
                           nullptr,
                           head,
                           m_Game.m_Zoom,
                           float(std::atan2(directionX, directionY)),
                           false))
        {
            return;
        }
        const Color flame = corruptedVfx ? Color(.58f, .08f, 1.0f) : Color(1.0f, .62f, .24f);
        const Color core = corruptedVfx ? Color(.82f, .42f, 1.0f) : Color(1.0f, .88f, .59f);
        const float size = 3 * m_Game.m_Zoom * fireVfxIntensity;
        r.Line(tail, head, size, flame.Radiance(5 * fireVfxIntensity));
        r.Ellipse(head, size, size, core.Radiance(7 * fireVfxIntensity));
    }
}
