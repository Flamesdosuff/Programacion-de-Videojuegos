#ifndef PHYSICS_H
#define PHYSICS_H

#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>
#include "Model.h"

// Playable fenced courtyard limits inside modeloEcenario.glb
// Fence + gate blocks (Cube..Cube.003) enclose X in [-4.0, 6.0], Z in [-8.0, 2.0], floor at Y ~ 3.0
struct PlayableBounds
{
    float minX = -3.72f;
    float maxX =  5.72f;
    float minZ = -7.72f;
    float maxZ =  1.72f;
    float floorBaseY    = 3.00f;
    float killFloorY    = 0.80f;
    float maxReachableY = 4.35f; // Above this, a resting projectile is unreachable by the player

    // Outer scenario safety void limits (projectiles fly freely past the player barrier up to here)
    float worldMinX = -15.0f;
    float worldMaxX =  15.0f;
    float worldMinZ = -18.0f;
    float worldMaxZ =  18.0f;

    bool isInsideXZ(const glm::vec3& p, float margin = 0.0f) const
    {
        return (p.x >= minX + margin && p.x <= maxX - margin &&
                p.z >= minZ + margin && p.z <= maxZ - margin);
    }

    bool isOutsideWorldVoid(const glm::vec3& p) const
    {
        return (p.x < worldMinX || p.x > worldMaxX ||
                p.z < worldMinZ || p.z > worldMaxZ ||
                p.y < killFloorY);
    }

    void clampXZ(glm::vec3& p, float margin = 0.0f) const
    {
        p.x = std::clamp(p.x, minX + margin, maxX - margin);
        p.z = std::clamp(p.z, minZ + margin, maxZ - margin);
    }
};

struct SolidCylinderObstacle
{
    glm::vec3 basePos;
    float radius;
    float height;
};

class SceneCollider
{
public:
    PlayableBounds bounds;

    void build(const std::vector<CollisionTriangle>& triangles, float cellSize = 0.5f)
    {
        tris = triangles;
        m_cellSize = cellSize;
        m_stamp = 1;
        m_triStamps.assign(tris.size(), 0);

        if (tris.empty())
        {
            m_gridW = m_gridH = 0;
            m_cells.clear();
            return;
        }

        m_minX = std::numeric_limits<float>::max();
        m_minZ = std::numeric_limits<float>::max();
        float maxX = std::numeric_limits<float>::lowest();
        float maxZ = std::numeric_limits<float>::lowest();

        for (const auto& t : tris)
        {
            m_minX = std::min(m_minX, t.aabbMin.x);
            m_minZ = std::min(m_minZ, t.aabbMin.z);
            maxX   = std::max(maxX,   t.aabbMax.x);
            maxZ   = std::max(maxZ,   t.aabbMax.z);
        }

        m_minX -= 0.5f;
        m_minZ -= 0.5f;
        maxX   += 0.5f;
        maxZ   += 0.5f;

        m_gridW = std::max(1, static_cast<int>(std::ceil((maxX - m_minX) / m_cellSize)));
        m_gridH = std::max(1, static_cast<int>(std::ceil((maxZ - m_minZ) / m_cellSize)));
        m_cells.assign(static_cast<size_t>(m_gridW) * static_cast<size_t>(m_gridH), {});

        for (uint32_t i = 0; i < static_cast<uint32_t>(tris.size()); ++i)
        {
            const auto& t = tris[i];
            int gx0 = clampX(toCellX(t.aabbMin.x));
            int gx1 = clampX(toCellX(t.aabbMax.x));
            int gz0 = clampZ(toCellZ(t.aabbMin.z));
            int gz1 = clampZ(toCellZ(t.aabbMax.z));
            for (int gz = gz0; gz <= gz1; ++gz)
            {
                for (int gx = gx0; gx <= gx1; ++gx)
                {
                    m_cells[static_cast<size_t>(gz) * m_gridW + gx].push_back(i);
                }
            }
        }
    }

    static glm::vec3 closestPointOnTriangle(const glm::vec3& p, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c)
    {
        glm::vec3 ab = b - a;
        glm::vec3 ac = c - a;
        glm::vec3 ap = p - a;
        float d1 = glm::dot(ab, ap);
        float d2 = glm::dot(ac, ap);
        if (d1 <= 0.0f && d2 <= 0.0f) return a;

        glm::vec3 bp = p - b;
        float d3 = glm::dot(ab, bp);
        float d4 = glm::dot(ac, bp);
        if (d3 >= 0.0f && d4 <= d3) return b;

        float vc = d1 * d4 - d3 * d2;
        if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f)
        {
            float v = d1 / (d1 - d3);
            return a + v * ab;
        }

        glm::vec3 cp = p - c;
        float d5 = glm::dot(ab, cp);
        float d6 = glm::dot(ac, cp);
        if (d6 >= 0.0f && d5 <= d6) return c;

        float vb = d5 * d2 - d1 * d6;
        if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f)
        {
            float w = d2 / (d2 - d6);
            return a + w * ac;
        }

        float va = d3 * d6 - d5 * d4;
        if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f)
        {
            float w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
            return b + w * (c - b);
        }

        float denom = 1.0f / (va + vb + vc);
        float v = vb * denom;
        float w = vc * denom;
        return a + ab * v + ac * w;
    }

    static bool rayTriangleIntersect(const glm::vec3& orig, const glm::vec3& dir,
                                     const glm::vec3& v0, const glm::vec3& v1, const glm::vec3& v2,
                                     float& outT)
    {
        const float EPS = 1e-6f;
        glm::vec3 e1 = v1 - v0;
        glm::vec3 e2 = v2 - v0;
        glm::vec3 pvec = glm::cross(dir, e2);
        float det = glm::dot(e1, pvec);
        if (std::fabs(det) < EPS) return false;

        float invDet = 1.0f / det;
        glm::vec3 tvec = orig - v0;
        float u = glm::dot(tvec, pvec) * invDet;
        if (u < 0.0f || u > 1.0f) return false;

        glm::vec3 qvec = glm::cross(tvec, e1);
        float v = glm::dot(dir, qvec) * invDet;
        if (v < 0.0f || u + v > 1.0f) return false;

        float t = glm::dot(e2, qvec) * invDet;
        if (t > EPS)
        {
            outT = t;
            return true;
        }
        return false;
    }

    // Raycast against scene triangles (fast spatial-grid AABB traversal)
    bool raycast(const glm::vec3& orig, const glm::vec3& dir, float maxDist,
                 glm::vec3& outHitPos, glm::vec3& outHitNormal, float& outDist)
    {
        if (tris.empty() || m_gridW == 0) return false;

        glm::vec3 endPt = orig + dir * maxDist;
        float rMinX = std::min(orig.x, endPt.x) - 0.1f;
        float rMaxX = std::max(orig.x, endPt.x) + 0.1f;
        float rMinZ = std::min(orig.z, endPt.z) - 0.1f;
        float rMaxZ = std::max(orig.z, endPt.z) + 0.1f;

        int gx0 = clampX(toCellX(rMinX));
        int gx1 = clampX(toCellX(rMaxX));
        int gz0 = clampZ(toCellZ(rMinZ));
        int gz1 = clampZ(toCellZ(rMaxZ));

        uint32_t stamp = nextStamp();
        bool hit = false;
        float bestT = maxDist;
        glm::vec3 bestN(0.0f, 1.0f, 0.0f);

        for (int gz = gz0; gz <= gz1; ++gz)
        {
            for (int gx = gx0; gx <= gx1; ++gx)
            {
                const auto& bucket = m_cells[static_cast<size_t>(gz) * m_gridW + gx];
                for (uint32_t idx : bucket)
                {
                    if (m_triStamps[idx] == stamp) continue;
                    m_triStamps[idx] = stamp;

                    const auto& t = tris[idx];
                    float hitT = 0.0f;
                    if (rayTriangleIntersect(orig, dir, t.v0, t.v1, t.v2, hitT) && hitT < bestT)
                    {
                        bestT = hitT;
                        bestN = (glm::dot(t.normal, dir) > 0.0f) ? -t.normal : t.normal;
                        hit = true;
                    }
                }
            }
        }

        if (hit)
        {
            outDist = bestT;
            outHitPos = orig + dir * bestT;
            outHitNormal = bestN;
        }
        return hit;
    }

    // Sample floor height directly below (x, z) up to (feetY + maxStepUp)
    bool sampleFloorHeight(float x, float z, float feetY, float maxStepUp, float& outFloorY)
    {
        if (tris.empty() || m_gridW == 0) return false;

        int gx0 = clampX(toCellX(x - 0.05f));
        int gx1 = clampX(toCellX(x + 0.05f));
        int gz0 = clampZ(toCellZ(z - 0.05f));
        int gz1 = clampZ(toCellZ(z + 0.05f));

        uint32_t stamp = nextStamp();
        float maxAcceptY = feetY + maxStepUp;
        float bestY = -1e9f;
        bool found = false;

        glm::vec3 rayOrig(x, maxAcceptY + 0.05f, z);
        glm::vec3 rayDir(0.0f, -1.0f, 0.0f);

        for (int gz = gz0; gz <= gz1; ++gz)
        {
            for (int gx = gx0; gx <= gx1; ++gx)
            {
                const auto& bucket = m_cells[static_cast<size_t>(gz) * m_gridW + gx];
                for (uint32_t idx : bucket)
                {
                    if (m_triStamps[idx] == stamp) continue;
                    m_triStamps[idx] = stamp;

                    const auto& t = tris[idx];
                    if (std::fabs(t.normal.y) < 0.55f) continue; // Only walkable floors/ramps
                    if (t.aabbMax.x < x || t.aabbMin.x > x || t.aabbMax.z < z || t.aabbMin.z > z) continue;
                    if (t.aabbMin.y > maxAcceptY) continue;

                    float hitT = 0.0f;
                    if (rayTriangleIntersect(rayOrig, rayDir, t.v0, t.v1, t.v2, hitT))
                    {
                        float hitY = rayOrig.y - hitT;
                        if (hitY <= maxAcceptY && hitY > bestY)
                        {
                            bestY = hitY;
                            found = true;
                        }
                    }
                }
            }
        }

        if (found)
            outFloorY = bestY;
        return found;
    }

    // Resolve sphere collision ONLY against actual 3D scene triangles (NO invisible player barrier!)
    // Reports max impact normal speed and contact position for 3D impact audio.
    bool resolveSphere(glm::vec3& center, glm::vec3& velocity, float radius,
                       float restitution, float groundFriction, bool& outGrounded,
                       float* outImpactSpeed = nullptr, glm::vec3* outImpactPos = nullptr)
    {
        outGrounded = false;
        bool collided = false;
        float maxImpact = 0.0f;
        glm::vec3 bestContact = center;

        if (!tris.empty() && m_gridW > 0)
        {
            for (int iter = 0; iter < 4; ++iter)
            {
                int gx0 = clampX(toCellX(center.x - radius));
                int gx1 = clampX(toCellX(center.x + radius));
                int gz0 = clampZ(toCellZ(center.z - radius));
                int gz1 = clampZ(toCellZ(center.z + radius));

                uint32_t stamp = nextStamp();
                bool hitInPass = false;

                for (int gz = gz0; gz <= gz1; ++gz)
                {
                    for (int gx = gx0; gx <= gx1; ++gx)
                    {
                        const auto& bucket = m_cells[static_cast<size_t>(gz) * m_gridW + gx];
                        for (uint32_t idx : bucket)
                        {
                            if (m_triStamps[idx] == stamp) continue;
                            m_triStamps[idx] = stamp;

                            const auto& t = tris[idx];
                            if (center.x + radius < t.aabbMin.x || center.x - radius > t.aabbMax.x ||
                                center.y + radius < t.aabbMin.y || center.y - radius > t.aabbMax.y ||
                                center.z + radius < t.aabbMin.z || center.z - radius > t.aabbMax.z)
                            {
                                continue;
                            }

                            glm::vec3 closest = closestPointOnTriangle(center, t.v0, t.v1, t.v2);
                            glm::vec3 diff = center - closest;
                            float dist2 = glm::dot(diff, diff);
                            if (dist2 < radius * radius)
                            {
                                float dist = std::sqrt(std::max(dist2, 1e-10f));
                                glm::vec3 n = (dist > 1e-5f) ? (diff / dist) : t.normal;
                                float pen = radius - dist;
                                center += n * pen;

                                float vn = glm::dot(velocity, n);
                                if (vn < 0.0f)
                                {
                                    float impactSpd = -vn;
                                    if (impactSpd > maxImpact)
                                    {
                                        maxImpact = impactSpd;
                                        bestContact = closest;
                                    }

                                    float bounce = (impactSpd < 0.45f) ? 0.0f : restitution;
                                    velocity -= (1.0f + bounce) * vn * n;

                                    if (n.y > 0.55f)
                                    {
                                        outGrounded = true;
                                        velocity.x *= (1.0f - groundFriction);
                                        velocity.z *= (1.0f - groundFriction);
                                    }
                                }
                                collided = true;
                                hitInPass = true;
                            }
                        }
                    }
                }
                if (!hitInPass) break;
            }
        }

        // Fallback floor contact if fast projectile slightly penetrates ground mesh
        float fy = 0.0f;
        if (sampleFloorHeight(center.x, center.z, center.y, 0.35f, fy))
        {
            if (center.y < fy + radius)
            {
                center.y = fy + radius;
                if (velocity.y < 0.0f)
                {
                    float impactSpd = -velocity.y;
                    if (impactSpd > maxImpact)
                    {
                        maxImpact = impactSpd;
                        bestContact = glm::vec3(center.x, fy, center.z);
                    }
                    velocity.y = (impactSpd < 0.45f) ? 0.0f : (-velocity.y * restitution);
                    velocity.x *= (1.0f - groundFriction);
                    velocity.z *= (1.0f - groundFriction);
                }
                outGrounded = true;
                collided = true;
            }
        }

        if (outImpactSpeed) *outImpactSpeed = maxImpact;
        if (outImpactPos)   *outImpactPos   = bestContact;
        return collided;
    }

    // Resolve player movement with gravity, floor support, horizontal wall sliding,
    // closed courtyard boundaries, and solid separation from targets (so player cannot knock targets by walking into them)
    void resolvePlayer(glm::vec3& feetPos, glm::vec3& velocity,
                       float radius, float height, float dt,
                       const std::vector<SolidCylinderObstacle>& solidTargets,
                       bool& outGrounded)
    {
        const float GRAVITY = -18.0f;
        velocity.y += GRAVITY * dt;
        if (velocity.y < -20.0f) velocity.y = -20.0f;

        // Horizontal step
        feetPos.x += velocity.x * dt;
        feetPos.z += velocity.z * dt;

        // Horizontal wall sliding using body-height sphere slices adapted to standing/crouching height
        if (!tris.empty() && m_gridW > 0)
        {
            const float sliceHeights[3] = {
                std::min(0.24f, height * 0.35f),
                height * 0.55f,
                std::max(0.30f, height - 0.16f)
            };
            for (int iter = 0; iter < 4; ++iter)
            {
                bool pushed = false;
                for (float sh : sliceHeights)
                {
                    glm::vec3 sc(feetPos.x, feetPos.y + sh, feetPos.z);
                    int gx0 = clampX(toCellX(sc.x - radius));
                    int gx1 = clampX(toCellX(sc.x + radius));
                    int gz0 = clampZ(toCellZ(sc.z - radius));
                    int gz1 = clampZ(toCellZ(sc.z + radius));

                    uint32_t stamp = nextStamp();
                    for (int gz = gz0; gz <= gz1; ++gz)
                    {
                        for (int gx = gx0; gx <= gx1; ++gx)
                        {
                            const auto& bucket = m_cells[static_cast<size_t>(gz) * m_gridW + gx];
                            for (uint32_t idx : bucket)
                            {
                                if (m_triStamps[idx] == stamp) continue;
                                m_triStamps[idx] = stamp;

                                const auto& t = tris[idx];
                                // Skip flat floor triangles during horizontal wall pass
                                if (std::fabs(t.normal.y) > 0.72f && t.aabbMax.y <= feetPos.y + 0.16f)
                                    continue;

                                if (sc.x + radius < t.aabbMin.x || sc.x - radius > t.aabbMax.x ||
                                    sc.y + radius < t.aabbMin.y || sc.y - radius > t.aabbMax.y ||
                                    sc.z + radius < t.aabbMin.z || sc.z - radius > t.aabbMax.z)
                                {
                                    continue;
                                }

                                glm::vec3 closest = closestPointOnTriangle(sc, t.v0, t.v1, t.v2);
                                glm::vec3 diff = sc - closest;
                                float dist2 = glm::dot(diff, diff);
                                if (dist2 < radius * radius)
                                {
                                    float dist = std::sqrt(std::max(dist2, 1e-10f));
                                    glm::vec3 n = (dist > 1e-5f) ? (diff / dist) : t.normal;
                                    // Project push to XZ plane for crisp wall sliding
                                    glm::vec2 nXZ(n.x, n.z);
                                    float nXZLen = glm::length(nXZ);
                                    if (nXZLen > 0.15f)
                                    {
                                        float pen = radius - dist;
                                        glm::vec2 push = (nXZ / nXZLen) * pen;
                                        feetPos.x += push.x;
                                        feetPos.z += push.y;
                                        sc.x = feetPos.x;
                                        sc.z = feetPos.z;
                                        pushed = true;
                                    }
                                }
                            }
                        }
                    }
                }
                if (!pushed) break;
            }
        }

        // Solid separation against targets so the player CANNOT walk into or knock down targets themselves
        for (const auto& obs : solidTargets)
        {
            if (feetPos.y + height < obs.basePos.y || feetPos.y > obs.basePos.y + obs.height)
                continue;

            glm::vec2 delta(feetPos.x - obs.basePos.x, feetPos.z - obs.basePos.z);
            float dist = glm::length(delta);
            float minDist = radius + obs.radius;
            if (dist < minDist)
            {
                glm::vec2 dir = (dist > 1e-4f) ? (delta / dist) : glm::vec2(1.0f, 0.0f);
                feetPos.x = obs.basePos.x + dir.x * minDist;
                feetPos.z = obs.basePos.z + dir.y * minDist;
            }
        }

        // Strict closed courtyard perimeter enforcement (zero chance of escaping playable zone)
        bounds.clampXZ(feetPos, radius);

        // Vertical step & floor resolution
        feetPos.y += velocity.y * dt;
        outGrounded = false;

        float floorY = bounds.floorBaseY;
        bool hasFloor = sampleFloorHeight(feetPos.x, feetPos.z, feetPos.y, 0.16f, floorY);
        if (!hasFloor) floorY = bounds.floorBaseY;

        if (feetPos.y <= floorY + 0.02f && velocity.y <= 0.0f)
        {
            feetPos.y = floorY;
            velocity.y = 0.0f;
            outGrounded = true;
        }
        else if (feetPos.y < floorY)
        {
            feetPos.y = floorY;
            velocity.y = 0.0f;
            outGrounded = true;
        }

        // Prevent jumping over the courtyard fence
        float maxPlayerFeetY = bounds.floorBaseY + 0.65f;
        if (feetPos.y > maxPlayerFeetY)
        {
            feetPos.y = maxPlayerFeetY;
            if (velocity.y > 0.0f) velocity.y = 0.0f;
        }
    }

private:
    std::vector<CollisionTriangle> tris;
    std::vector<std::vector<uint32_t>> m_cells;
    std::vector<uint32_t> m_triStamps;
    uint32_t m_stamp = 1;
    float m_minX = 0.0f;
    float m_minZ = 0.0f;
    float m_cellSize = 0.5f;
    int m_gridW = 0;
    int m_gridH = 0;

    int toCellX(float x) const { return static_cast<int>(std::floor((x - m_minX) / m_cellSize)); }
    int toCellZ(float z) const { return static_cast<int>(std::floor((z - m_minZ) / m_cellSize)); }
    int clampX(int gx) const { return std::clamp(gx, 0, m_gridW - 1); }
    int clampZ(int gz) const { return std::clamp(gz, 0, m_gridH - 1); }

    uint32_t nextStamp()
    {
        ++m_stamp;
        if (m_stamp == 0)
        {
            std::fill(m_triStamps.begin(), m_triStamps.end(), 0);
            m_stamp = 1;
        }
        return m_stamp;
    }
};

#endif
