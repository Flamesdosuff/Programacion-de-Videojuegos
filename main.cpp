#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "Shader.h"
#include "Camera.h"
#include "Mesh.h"
#include "Model.h"
#include "Physics.h"
#include "SpawnConfig.h"
#include "Hud2D.h"
#include "AudioSystem.h"

// ============================================================
// Global Constants (easily configurable)
// ============================================================
constexpr unsigned int INIT_WINDOW_W = 1280;
constexpr unsigned int INIT_WINDOW_H = 720;

constexpr float PLAYER_EYE_HEIGHT        = 0.90f;
constexpr float PLAYER_CROUCH_EYE_HEIGHT = 0.50f;
constexpr float PLAYER_RADIUS            = 0.24f;
constexpr float PLAYER_HEIGHT            = 1.00f;
constexpr float PLAYER_CROUCH_HEIGHT     = 0.58f;
constexpr float PLAYER_WALK_SPEED        = 3.40f;
constexpr float PLAYER_CROUCH_SPEED      = 1.85f;
constexpr float CROUCH_LERP_SPEED        = 10.0f;

constexpr float PICKUP_RANGE             = 2.35f;
constexpr float HOLD_DISTANCE            = 0.80f;
constexpr float MIN_THROW_SPEED          = 7.80f;
constexpr float MAX_THROW_SPEED          = 16.80f;
constexpr float MIN_THROW_UPWARD_BOOST   = 1.35f;
constexpr float MAX_THROW_UPWARD_BOOST   = 2.25f;
constexpr float THROW_CHARGE_DURATION    = 1.35f; // seconds to reach 100% charge
constexpr float CHARGED_SFX_THRESHOLD    = 0.35f;

constexpr float PROJECTILE_GRAVITY       = -18.0f;
constexpr float TARGET_GRAVITY           = -18.0f;
constexpr float MOCK_INTERVAL_MIN        = 5.0f;
constexpr float MOCK_INTERVAL_MAX        = 10.5f;

// ============================================================
// Runtime Entities
// ============================================================
struct ThrowableEntity
{
    int id = 0;
    std::string modelPath;
    std::string name;
    Model* model = nullptr;

    glm::vec3 spawnPos    = glm::vec3(0.0f);
    glm::vec3 position    = glm::vec3(0.0f);
    glm::vec3 velocity    = glm::vec3(0.0f);
    glm::vec3 angularVel  = glm::vec3(0.0f);
    glm::vec3 rotationDeg = glm::vec3(0.0f);

    float scale  = 0.70f;
    float radius = 0.14f;

    bool isHeld     = false;
    bool isGrounded = false;
    bool wasThrown  = false;
    float stuckTimer          = 0.0f;
    float rescueFlashTimer    = 0.0f;
    float impactSoundCooldown = 0.0f;
};

struct TargetEntity
{
    int id = 0;
    glm::vec3 spawnPos = glm::vec3(0.0f);
    float spawnYaw     = 0.0f;
    float scale        = 1.0f;

    glm::vec3 position = glm::vec3(0.0f);
    glm::vec3 velocity = glm::vec3(0.0f);
    float yaw          = 0.0f;

    // Knockdown / physics reaction state
    bool isHit         = false;
    float fallAngleDeg = 0.0f;      // 0 = upright, ~86 = flat on floor
    float fallSpeedDeg = 0.0f;
    glm::vec3 fallAxis = glm::vec3(1.0f, 0.0f, 0.0f);
    float hitFlashTimer = 0.0f;

    // Periodic 3D mocking audio timer
    float mockTimer = 4.0f;

    // Local bounding info (bottom-centered pivot)
    float halfWidth = 0.22f;
    float height    = 0.90f;
    float halfDepth = 0.14f;
};

// ============================================================
// Simple Procedural 3D Beacon/Diamond (Victory & Debug markers)
// ============================================================
struct PrimitiveMesh
{
    unsigned int VAO = 0, VBO = 0, EBO = 0;
    unsigned int indexCount = 0;

    void createOctahedron()
    {
        std::vector<Vertex> verts;
        std::vector<unsigned int> inds;

        const glm::vec3 pts[6] = {
            { 0.0f,  1.0f,  0.0f }, // 0 top
            { 0.0f, -1.0f,  0.0f }, // 1 bottom
            { 1.0f,  0.0f,  0.0f }, // 2 +X
            {-1.0f,  0.0f,  0.0f }, // 3 -X
            { 0.0f,  0.0f,  1.0f }, // 4 +Z
            { 0.0f,  0.0f, -1.0f }  // 5 -Z
        };
        const int faces[8][3] = {
            {0,4,2}, {0,2,5}, {0,5,3}, {0,3,4},
            {1,2,4}, {1,5,2}, {1,3,5}, {1,4,3}
        };

        for (int f = 0; f < 8; ++f)
        {
            glm::vec3 p0 = pts[faces[f][0]];
            glm::vec3 p1 = pts[faces[f][1]];
            glm::vec3 p2 = pts[faces[f][2]];
            glm::vec3 n = glm::normalize(glm::cross(p1 - p0, p2 - p0));
            unsigned int base = static_cast<unsigned int>(verts.size());
            for (glm::vec3 p : { p0, p1, p2 })
            {
                Vertex v;
                v.Position = p;
                v.Normal = n;
                v.TexCoords = glm::vec2(0.0f);
                v.Color = glm::vec4(1.0f);
                verts.push_back(v);
            }
            inds.push_back(base + 0);
            inds.push_back(base + 1);
            inds.push_back(base + 2);
        }

        indexCount = static_cast<unsigned int>(inds.size());
        glGenVertexArrays(1, &VAO);
        glGenBuffers(1, &VBO);
        glGenBuffers(1, &EBO);
        glBindVertexArray(VAO);
        glBindBuffer(GL_ARRAY_BUFFER, VBO);
        glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(Vertex), verts.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, inds.size() * sizeof(unsigned int), inds.data(), GL_STATIC_DRAW);

        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Position));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Normal));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, TexCoords));
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Color));
        glBindVertexArray(0);
    }

    void draw() const
    {
        if (VAO == 0) return;
        glBindVertexArray(VAO);
        glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT, 0);
        glBindVertexArray(0);
    }

    void destroy()
    {
        if (EBO) { glDeleteBuffers(1, &EBO); EBO = 0; }
        if (VBO) { glDeleteBuffers(1, &VBO); VBO = 0; }
        if (VAO) { glDeleteVertexArrays(1, &VAO); VAO = 0; }
    }
};

// ============================================================
// Global Game State
// ============================================================
int gWindowW = INIT_WINDOW_W;
int gWindowH = INIT_WINDOW_H;

Camera gCamera(glm::vec3(4.50f, 3.92f, 0.80f), glm::vec3(0.0f, 1.0f, 0.0f), -90.0f, 0.0f);
glm::vec3 gPlayerFeetPos(4.50f, 3.02f, 0.80f);
glm::vec3 gPlayerVelocity(0.0f);
bool  gPlayerGrounded     = true;
bool  gIsCrouching        = false;
float gCurrentEyeHeight   = PLAYER_EYE_HEIGHT;
float gCurrentPlayerHeight = PLAYER_HEIGHT;

bool  gFirstMouse     = true;
float gLastMouseX     = INIT_WINDOW_W * 0.5f;
float gLastMouseY     = INIT_WINDOW_H * 0.5f;
bool  gCursorCaptured = true;

// Models, physics, HUD, audio
Model gScenarioModel;
Model gTargetModel;
std::unordered_map<std::string, std::unique_ptr<Model>> gProjectileModels;
SceneCollider gSceneCollider;
Hud2D gHud;
AudioSystem gAudio;

// Config & entities
SpawnsConfig gConfig;
std::string gConfigWritePath;
std::vector<ThrowableEntity> gProjectiles;
std::vector<TargetEntity> gTargets;

int gHeldProjectileIdx  = -1;
int gAimedProjectileIdx = -1;

// Charge-to-throw state
bool  gIsChargingThrow       = false;
float gThrowCharge           = 0.0f; // 0.0 to 1.0
bool  gFullChargeTriggered   = false;
bool  gWaitThrowBtnRelease   = false;

// Game progression
bool  gVictory     = false;
float gVictoryTime = 0.0f;

// Debug spawn registration mode
bool      gDebugMode     = false;
bool      gDebugFreeFly  = false;
int       gDebugProjSlot = 0;
glm::vec3 gDebugAimPoint(0.0f);
bool      gDebugAimValid = false;

// RNG for staggered target mocking intervals and variants
std::mt19937 gRng(1337u);

// Edge-triggered key / mouse trackers
struct EdgeInput
{
    bool prev[GLFW_KEY_LAST + 1] = {};
    bool prevMouse[8] = {};

    bool keyJustPressed(GLFWwindow* win, int key)
    {
        bool cur = (glfwGetKey(win, key) == GLFW_PRESS);
        bool jp = cur && !prev[key];
        prev[key] = cur;
        return jp;
    }

    bool mouseJustPressed(GLFWwindow* win, int btn)
    {
        bool cur = (glfwGetMouseButton(win, btn) == GLFW_PRESS);
        bool jp = cur && !prevMouse[btn];
        prevMouse[btn] = cur;
        return jp;
    }
} gInput;

// ============================================================
// Helper Functions
// ============================================================
float randomRange(float minVal, float maxVal)
{
    std::uniform_real_distribution<float> dist(minVal, maxVal);
    return dist(gRng);
}

int randomInt(int minVal, int maxVal)
{
    std::uniform_int_distribution<int> dist(minVal, maxVal);
    return dist(gRng);
}

// Compute yaw angle (degrees) so monitoapegar's painted front (-Z local face) looks at targetPos
float computeFacingYawToPlayer(const glm::vec3& targetPos, const glm::vec3& playerPos)
{
    float dx = playerPos.x - targetPos.x;
    float dz = playerPos.z - targetPos.z;
    if (dx * dx + dz * dz < 1e-6f)
        return 0.0f;
    return glm::degrees(std::atan2(-dx, -dz));
}

void cancelThrowCharge()
{
    if (gIsChargingThrow || gThrowCharge > 0.0f || gFullChargeTriggered)
    {
        gIsChargingThrow = false;
        gThrowCharge = 0.0f;
        gFullChargeTriggered = false;
        gAudio.stopChargeSounds();
    }
}

Model* getOrLoadProjectileModel(const std::string& path)
{
    auto it = gProjectileModels.find(path);
    if (it != gProjectileModels.end())
        return it->second.get();

    auto mdl = std::make_unique<Model>();
    if (!mdl->load(path, ModelPivotMode::CenterAll, false))
        return nullptr;

    Model* raw = mdl.get();
    gProjectileModels[path] = std::move(mdl);
    return raw;
}

float computeProjectileRadius(const Model* mdl, float scale)
{
    if (!mdl || !mdl->loaded) return 0.14f;
    glm::vec3 sz = mdl->boundsSize * scale;
    float avg = (sz.x + sz.y + sz.z) / 3.0f;
    return std::clamp(avg * 0.48f, 0.09f, 0.24f);
}

void rebuildEntitiesFromConfig(bool resetPlayer = true)
{
    cancelThrowCharge();
    gHeldProjectileIdx = -1;
    gAimedProjectileIdx = -1;
    gVictory = false;
    gVictoryTime = 0.0f;
    gAudio.stopAllEffects();

    if (resetPlayer)
    {
        gPlayerFeetPos = gConfig.player.position;
        gSceneCollider.bounds.clampXZ(gPlayerFeetPos, PLAYER_RADIUS);
        float fy = gSceneCollider.bounds.floorBaseY;
        if (gSceneCollider.sampleFloorHeight(gPlayerFeetPos.x, gPlayerFeetPos.z, gPlayerFeetPos.y + 0.2f, 0.5f, fy))
            gPlayerFeetPos.y = fy;
        gPlayerVelocity = glm::vec3(0.0f);
        gIsCrouching = false;
        gCurrentEyeHeight = PLAYER_EYE_HEIGHT;
        gCurrentPlayerHeight = PLAYER_HEIGHT;
        gCamera.SetAngles(gConfig.player.yaw, -5.0f);
        gCamera.Position = gPlayerFeetPos + glm::vec3(0.0f, gCurrentEyeHeight, 0.0f);
    }

    // Build throwables
    gProjectiles.clear();
    for (size_t i = 0; i < gConfig.projectiles.size(); ++i)
    {
        const auto& pd = gConfig.projectiles[i];
        Model* mdl = getOrLoadProjectileModel(pd.modelPath);
        ThrowableEntity e;
        e.id = static_cast<int>(i);
        e.modelPath = pd.modelPath;
        e.name = pd.name;
        e.model = mdl;
        e.scale = pd.scale;
        e.radius = computeProjectileRadius(mdl, pd.scale);

        glm::vec3 sp = pd.position;
        float fy = sp.y;
        if (gSceneCollider.sampleFloorHeight(sp.x, sp.z, sp.y + 0.3f, 0.5f, fy))
            sp.y = fy;
        e.spawnPos = glm::vec3(sp.x, sp.y + e.radius + 0.02f, sp.z);
        e.position = e.spawnPos;
        gProjectiles.push_back(e);
    }

    // Build targets
    gTargets.clear();
    size_t numTargets = gConfig.targets.size();
    if (gConfig.targetCount > 0 && static_cast<size_t>(gConfig.targetCount) < numTargets)
        numTargets = static_cast<size_t>(gConfig.targetCount);

    for (size_t i = 0; i < numTargets; ++i)
    {
        const auto& td = gConfig.targets[i];
        TargetEntity t;
        t.id = static_cast<int>(i);
        t.scale = td.scale;

        glm::vec3 sp = td.position;
        float fy = sp.y;
        if (gSceneCollider.sampleFloorHeight(sp.x, sp.z, sp.y + 0.3f, 0.5f, fy))
            sp.y = fy;
        t.spawnPos = glm::vec3(sp.x, fy, sp.z);
        t.position = t.spawnPos;

        // Orient front toward player immediately
        t.spawnYaw = computeFacingYawToPlayer(t.position, gPlayerFeetPos);
        t.yaw = t.spawnYaw;

        // Stagger mocking timer per target so they don't all taunt at once
        t.mockTimer = randomRange(1.8f, 7.5f) + static_cast<float>(i) * 0.9f;

        if (gTargetModel.loaded)
        {
            t.halfWidth = std::max(0.20f, gTargetModel.boundsSize.x * 0.5f * t.scale);
            t.height    = std::max(0.70f, gTargetModel.boundsSize.y * t.scale);
            t.halfDepth = std::max(0.14f, gTargetModel.boundsSize.z * 0.5f * t.scale);
        }
        gTargets.push_back(t);
    }
}

void rescueProjectile(ThrowableEntity& p, const std::string& reason)
{
    p.position = p.spawnPos;
    p.velocity = glm::vec3(0.0f);
    p.angularVel = glm::vec3(0.0f);
    p.rotationDeg = glm::vec3(0.0f);
    p.wasThrown = false;
    p.isHeld = false;
    p.stuckTimer = 0.0f;
    p.rescueFlashTimer = 1.2f;
    p.impactSoundCooldown = 0.25f;
    std::cout << "[Rescate] " << p.name << " devuelto a su posicion accesible ("
              << reason << "): (" << p.spawnPos.x << ", " << p.spawnPos.y << ", " << p.spawnPos.z << ")" << std::endl;
}

void resetMatch()
{
    std::cout << "\n[Partida] Reiniciando objetivos, proyectiles y estado de victoria..." << std::endl;
    rebuildEntitiesFromConfig(false);
}

int countKnockedTargets()
{
    int count = 0;
    for (const auto& t : gTargets)
        if (t.isHit) ++count;
    return count;
}

int findBestPickupProjectile()
{
    if (gHeldProjectileIdx != -1) return -1;

    int bestIdx = -1;
    float bestScore = 1e9f;

    for (size_t i = 0; i < gProjectiles.size(); ++i)
    {
        const auto& p = gProjectiles[i];
        if (p.isHeld) continue;

        glm::vec3 toObj = p.position - gCamera.Position;
        float dist = glm::length(toObj);
        if (dist > PICKUP_RANGE || dist < 0.05f) continue;

        glm::vec3 dir = toObj / dist;
        float cosAngle = glm::dot(gCamera.Front, dir);
        if (cosAngle < 0.80f) continue;

        float score = (1.0f - cosAngle) * 4.5f + dist * 0.35f;
        if (score < bestScore)
        {
            bestScore = score;
            bestIdx = static_cast<int>(i);
        }
    }
    return bestIdx;
}

// ============================================================
// GLFW Callbacks
// ============================================================
void FramebufferSizeCallback(GLFWwindow* /*window*/, int width, int height)
{
    gWindowW = std::max(1, width);
    gWindowH = std::max(1, height);
    glViewport(0, 0, gWindowW, gWindowH);
}

void MouseCallback(GLFWwindow* /*window*/, double xposIn, double yposIn)
{
    if (!gCursorCaptured) return;

    float xpos = static_cast<float>(xposIn);
    float ypos = static_cast<float>(yposIn);

    if (gFirstMouse)
    {
        gLastMouseX = xpos;
        gLastMouseY = ypos;
        gFirstMouse = false;
        return;
    }

    float xoffset = xpos - gLastMouseX;
    float yoffset = gLastMouseY - ypos;
    gLastMouseX = xpos;
    gLastMouseY = ypos;

    gCamera.ProcessMouseMovement(xoffset, yoffset);
}

// ============================================================
// Input Processing
// ============================================================
void processInput(GLFWwindow* window, float dt)
{
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);

    // Toggle cursor capture
    if (gInput.keyJustPressed(window, GLFW_KEY_TAB))
    {
        gCursorCaptured = !gCursorCaptured;
        glfwSetInputMode(window, GLFW_CURSOR, gCursorCaptured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
        gFirstMouse = true;
    }

    // Toggle Debug Mode (F1 or B)
    if (gInput.keyJustPressed(window, GLFW_KEY_F1) || gInput.keyJustPressed(window, GLFW_KEY_B))
    {
        gDebugMode = !gDebugMode;
        if (!gDebugMode)
        {
            gDebugFreeFly = false;
            std::cout << "[DEBUG] Modo Debug DESACTIVADO." << std::endl;
        }
        else
        {
            std::cout << "[DEBUG] Modo Debug ACTIVADO." << std::endl;
        }
    }

    // Reset entire match (R)
    if (gInput.keyJustPressed(window, GLFW_KEY_R))
    {
        resetMatch();
    }

    // Manual rescue of throwables (V)
    if (gInput.keyJustPressed(window, GLFW_KEY_V))
    {
        cancelThrowCharge();
        if (gHeldProjectileIdx != -1)
        {
            gProjectiles[gHeldProjectileIdx].isHeld = false;
            gHeldProjectileIdx = -1;
        }
        for (auto& p : gProjectiles)
            rescueProjectile(p, "rescate manual [V]");
    }

    // Crouch with Shift (no sprint, no jump, no arrow keys)
    gIsCrouching = (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ||
                    glfwGetKey(window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS);

    // Player movement strictly in XZ plane (WASD only, completely independent of camera Pitch)
    glm::vec3 moveDir(0.0f);
    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) moveDir += gCamera.FlatFront;
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) moveDir -= gCamera.FlatFront;
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) moveDir += gCamera.FlatRight;
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) moveDir -= gCamera.FlatRight;

    float moveSpeed = gIsCrouching ? PLAYER_CROUCH_SPEED : PLAYER_WALK_SPEED;

    if (gDebugMode && gDebugFreeFly)
    {
        glm::vec3 flyDir(0.0f);
        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) flyDir += gCamera.Front;
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) flyDir -= gCamera.Front;
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) flyDir += gCamera.Right;
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) flyDir -= gCamera.Right;
        if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS)        flyDir += glm::vec3(0.0f, 1.0f, 0.0f);
        if (glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS) flyDir -= glm::vec3(0.0f, 1.0f, 0.0f);
        if (glm::length(flyDir) > 0.001f)
            gPlayerFeetPos += glm::normalize(flyDir) * (PLAYER_WALK_SPEED * 1.4f) * dt;
        gPlayerVelocity = glm::vec3(0.0f);
    }
    else
    {
        if (glm::length(moveDir) > 0.001f)
        {
            moveDir = glm::normalize(moveDir);
            gPlayerVelocity.x = moveDir.x * moveSpeed;
            gPlayerVelocity.z = moveDir.z * moveSpeed;
        }
        else
        {
            gPlayerVelocity.x = 0.0f;
            gPlayerVelocity.z = 0.0f;
        }
    }

    // Grab / Charge-Throw / Drop mechanics
    bool pressGrab     = gInput.keyJustPressed(window, GLFW_KEY_E);
    bool pressDrop     = gInput.keyJustPressed(window, GLFW_KEY_Q);
    bool leftClickJust = gCursorCaptured && gInput.mouseJustPressed(window, GLFW_MOUSE_BUTTON_LEFT);
    bool rightClick    = gCursorCaptured && gInput.mouseJustPressed(window, GLFW_MOUSE_BUTTON_RIGHT);

    bool throwBtnHeld = (gCursorCaptured && glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS) ||
                        (glfwGetKey(window, GLFW_KEY_F) == GLFW_PRESS);

    if (gWaitThrowBtnRelease && !throwBtnHeld)
        gWaitThrowBtnRelease = false;

    if (gHeldProjectileIdx == -1)
    {
        cancelThrowCharge();
        if (pressGrab || leftClickJust)
        {
            int idx = findBestPickupProjectile();
            if (idx != -1)
            {
                gHeldProjectileIdx = idx;
                auto& p = gProjectiles[idx];
                p.isHeld = true;
                p.wasThrown = false;
                p.velocity = glm::vec3(0.0f);
                p.angularVel = glm::vec3(0.0f);
                p.stuckTimer = 0.0f;
                gWaitThrowBtnRelease = true; // Avoid charging on the same click that picked it up
                gAudio.playPickup();
                std::cout << "[Jugador] Tomaste: " << p.name << std::endl;
            }
        }
    }
    else
    {
        auto& held = gProjectiles[gHeldProjectileIdx];

        // Drop / release gently
        if (pressDrop || rightClick || pressGrab)
        {
            cancelThrowCharge();
            held.isHeld = false;
            held.wasThrown = false;
            held.velocity = gCamera.FlatFront * 1.4f + glm::vec3(0.0f, 0.4f, 0.0f);
            held.angularVel = glm::vec3(0.0f);
            std::cout << "[Jugador] Soltaste: " << held.name << std::endl;
            gHeldProjectileIdx = -1;
        }
        else if (!gWaitThrowBtnRelease)
        {
            if (throwBtnHeld)
            {
                if (!gIsChargingThrow)
                {
                    gIsChargingThrow = true;
                    gThrowCharge = 0.0f;
                    gFullChargeTriggered = false;
                    gAudio.startCharging();
                }

                gThrowCharge = std::min(1.0f, gThrowCharge + dt / THROW_CHARGE_DURATION);
                if (gThrowCharge >= 1.0f && !gFullChargeTriggered)
                {
                    gFullChargeTriggered = true;
                    gAudio.startFullyChargedLoop();
                }
            }
            else if (gIsChargingThrow)
            {
                // Released throw button -> launch with charged speed!
                float charge = gThrowCharge;
                bool isChargedThrow = (charge >= CHARGED_SFX_THRESHOLD);
                float throwSpeed = glm::mix(MIN_THROW_SPEED, MAX_THROW_SPEED, charge);
                float upBoost    = glm::mix(MIN_THROW_UPWARD_BOOST, MAX_THROW_UPWARD_BOOST, charge);

                held.isHeld = false;
                held.wasThrown = true;
                held.isGrounded = false;
                held.stuckTimer = 0.0f;
                held.impactSoundCooldown = 0.08f;
                held.velocity = gCamera.Front * throwSpeed
                              + glm::vec3(0.0f, upBoost, 0.0f)
                              + glm::vec3(gPlayerVelocity.x, 0.0f, gPlayerVelocity.z) * 0.30f;
                held.angularVel = glm::vec3(260.0f, 140.0f, 90.0f) * (1.0f + 0.6f * charge);

                gAudio.playThrow(isChargedThrow);
                std::cout << "[Jugador] Lanzaste: " << held.name
                          << " (carga=" << static_cast<int>(charge * 100.0f) << "%)" << std::endl;

                gIsChargingThrow = false;
                gThrowCharge = 0.0f;
                gFullChargeTriggered = false;
                gHeldProjectileIdx = -1;
            }
        }
    }

    // Debug Mode Coordinate Registration Controls
    if (gDebugMode)
    {
        if (gInput.keyJustPressed(window, GLFW_KEY_N))
        {
            gDebugFreeFly = !gDebugFreeFly;
            std::cout << "[DEBUG] Vuelo libre (Noclip): " << (gDebugFreeFly ? "ON" : "OFF") << std::endl;
        }

        for (int k = 0; k < 8; ++k)
        {
            if (gInput.keyJustPressed(window, GLFW_KEY_1 + k))
            {
                gDebugProjSlot = k;
                std::cout << "[DEBUG] Ranura seleccionada: objecto" << (k + 1) << ".glb" << std::endl;
            }
        }

        if (gInput.keyJustPressed(window, GLFW_KEY_P))
        {
            glm::vec3 pt = gDebugAimValid ? gDebugAimPoint : gPlayerFeetPos;
            if (static_cast<size_t>(gDebugProjSlot) < gConfig.projectiles.size())
            {
                gConfig.projectiles[gDebugProjSlot].position = pt;
                auto& pd = gConfig.projectiles[gDebugProjSlot];
                std::cout << std::fixed << std::setprecision(3)
                          << "[DEBUG] Registrado spawn de " << pd.name << " (" << pd.modelPath << "): "
                          << "{ \"x\": " << pt.x << ", \"y\": " << pt.y << ", \"z\": " << pt.z << " }" << std::endl;
                gDebugProjSlot = (gDebugProjSlot + 1) % static_cast<int>(gConfig.projectiles.size());
                rebuildEntitiesFromConfig(false);
            }
        }

        if (gInput.keyJustPressed(window, GLFW_KEY_T))
        {
            glm::vec3 pt = gDebugAimValid ? gDebugAimPoint : gPlayerFeetPos;
            float yawDeg = computeFacingYawToPlayer(pt, gPlayerFeetPos);

            if (gIsCrouching) // Shift+T resets list
            {
                gConfig.targets.clear();
                std::cout << "[DEBUG] Lista de objetivos reiniciada para nuevo registro." << std::endl;
            }

            TargetSpawnData td;
            td.position = pt;
            td.yaw = yawDeg;
            td.scale = 1.0f;
            gConfig.targets.push_back(td);
            gConfig.targetCount = static_cast<int>(gConfig.targets.size());

            std::cout << std::fixed << std::setprecision(3)
                      << "[DEBUG] Registrado objetivo monitoapegar #" << gConfig.targets.size() << ": "
                      << "{ \"x\": " << pt.x << ", \"y\": " << pt.y << ", \"z\": " << pt.z
                      << ", \"yaw\": " << yawDeg << " }" << std::endl;
            rebuildEntitiesFromConfig(false);
        }

        if (gInput.keyJustPressed(window, GLFW_KEY_BACKSPACE))
        {
            if (gConfig.targets.size() > 1)
            {
                gConfig.targets.pop_back();
                gConfig.targetCount = static_cast<int>(gConfig.targets.size());
                std::cout << "[DEBUG] Eliminado ultimo objetivo. Total actual: " << gConfig.targets.size() << std::endl;
                rebuildEntitiesFromConfig(false);
            }
        }

        if (gInput.keyJustPressed(window, GLFW_KEY_U))
        {
            gConfig.player.position = gPlayerFeetPos;
            gConfig.player.yaw = gCamera.Yaw;
            std::cout << std::fixed << std::setprecision(3)
                      << "[DEBUG] Registrado spawn de JUGADOR: "
                      << "{ \"x\": " << gPlayerFeetPos.x << ", \"y\": " << gPlayerFeetPos.y
                      << ", \"z\": " << gPlayerFeetPos.z << ", \"yaw\": " << gCamera.Yaw << " }" << std::endl;
        }

        if (gInput.keyJustPressed(window, GLFW_KEY_G))
        {
            gConfig.saveToFile(gConfigWritePath);
            if (gConfigWritePath != "spawns_config.json")
                gConfig.saveToFile("spawns_config.json");
        }

        if (gInput.keyJustPressed(window, GLFW_KEY_L))
        {
            std::string p = SpawnsConfig::resolveConfigPathForRead();
            if (!p.empty() && gConfig.loadFromFile(p))
                rebuildEntitiesFromConfig(true);
        }
    }
}

// ============================================================
// Physics & Gameplay Simulation Step
// ============================================================
void updateSimulation(float dt, float currentTime)
{
    dt = std::min(dt, 0.05f);

    // 1. Smoothly interpolate crouch eye/collider height
    float targetEyeH  = gIsCrouching ? PLAYER_CROUCH_EYE_HEIGHT : PLAYER_EYE_HEIGHT;
    float targetBodyH = gIsCrouching ? PLAYER_CROUCH_HEIGHT : PLAYER_HEIGHT;
    float crouchT = std::min(1.0f, dt * CROUCH_LERP_SPEED);
    gCurrentEyeHeight    = glm::mix(gCurrentEyeHeight, targetEyeH, crouchT);
    gCurrentPlayerHeight = glm::mix(gCurrentPlayerHeight, targetBodyH, crouchT);

    // 2. Build solid obstacle list for standing targets so player cannot knock them over by walking
    std::vector<SolidCylinderObstacle> solidTargets;
    solidTargets.reserve(gTargets.size());
    for (const auto& t : gTargets)
    {
        if (!t.isHit)
            solidTargets.push_back({ t.position, std::max(t.halfWidth, t.halfDepth) + 0.08f, t.height });
    }

    // 3. Player physics & collision (clamped inside playable courtyard barrier!)
    if (!(gDebugMode && gDebugFreeFly))
    {
        gSceneCollider.resolvePlayer(gPlayerFeetPos, gPlayerVelocity,
                                     PLAYER_RADIUS, gCurrentPlayerHeight, dt,
                                     solidTargets, gPlayerGrounded);
    }
    gCamera.Position = gPlayerFeetPos + glm::vec3(0.0f, gCurrentEyeHeight, 0.0f);

    // Update 3D spatial audio listener every frame
    gAudio.updateListener(gCamera.Position, gCamera.Front, gCamera.Up);

    // 4. Update Debug Mode aim raycast marker
    if (gDebugMode)
    {
        glm::vec3 hitPos, hitNorm;
        float hitDist = 0.0f;
        if (gSceneCollider.raycast(gCamera.Position, gCamera.Front, 25.0f, hitPos, hitNorm, hitDist))
        {
            gDebugAimPoint = hitPos;
            gDebugAimValid = true;
        }
        else
        {
            gDebugAimPoint = gPlayerFeetPos + gCamera.FlatFront * 2.0f;
            gDebugAimPoint.y = gSceneCollider.bounds.floorBaseY;
            gDebugAimValid = false;
        }
    }

    // 5. Update held projectile position smoothly in front of camera (with subtle charge shake)
    if (gHeldProjectileIdx != -1)
    {
        auto& held = gProjectiles[gHeldProjectileIdx];
        float safeHoldDist = HOLD_DISTANCE;
        glm::vec3 hitPos, hitNorm;
        float wallDist = 0.0f;
        if (gSceneCollider.raycast(gCamera.Position, gCamera.Front, HOLD_DISTANCE + held.radius + 0.12f, hitPos, hitNorm, wallDist))
        {
            safeHoldDist = std::max(0.32f, wallDist - held.radius - 0.12f);
        }

        glm::vec3 shake(0.0f);
        if (gIsChargingThrow && gThrowCharge > 0.05f)
        {
            float amp = 0.008f * gThrowCharge;
            shake = gCamera.Right * (std::sin(currentTime * 48.0f) * amp)
                  + gCamera.Up    * (std::cos(currentTime * 54.0f) * amp);
        }

        glm::vec3 targetHoldPos = gCamera.Position
                                + gCamera.Front * safeHoldDist
                                + gCamera.Right * 0.22f
                                - gCamera.Up * 0.16f
                                + shake;
        held.position = glm::mix(held.position, targetHoldPos, std::min(1.0f, dt * 22.0f));
        held.rotationDeg = glm::vec3(0.0f, -gCamera.Yaw - 90.0f, 0.0f);
    }

    // 6. Sub-stepped physics for free projectiles (NO invisible player barrier!)
    const int subSteps = 3;
    const float subDt = dt / static_cast<float>(subSteps);

    for (auto& p : gProjectiles)
    {
        if (p.rescueFlashTimer > 0.0f)
            p.rescueFlashTimer = std::max(0.0f, p.rescueFlashTimer - dt);
        if (p.impactSoundCooldown > 0.0f)
            p.impactSoundCooldown = std::max(0.0f, p.impactSoundCooldown - dt);

        if (p.isHeld) continue;

        for (int s = 0; s < subSteps; ++s)
        {
            p.velocity.y += PROJECTILE_GRAVITY * subDt;
            p.velocity *= (1.0f - 0.16f * subDt);
            p.position += p.velocity * subDt;

            bool grounded = false;
            float impactSpeed = 0.0f;
            glm::vec3 impactPos(0.0f);
            bool hitScene = gSceneCollider.resolveSphere(
                p.position, p.velocity, p.radius, 0.48f, 0.14f, grounded, &impactSpeed, &impactPos);
            p.isGrounded = grounded;

            if (hitScene && impactSpeed > 1.75f && p.impactSoundCooldown <= 0.0f)
            {
                gAudio.playOtherImpact3D(impactPos, impactSpeed / 8.5f);
                p.impactSoundCooldown = 0.16f;
            }

            if (grounded)
            {
                p.angularVel *= (1.0f - 4.5f * subDt);
                if (glm::length(p.velocity) < 0.18f)
                {
                    p.velocity = glm::vec3(0.0f);
                    p.angularVel = glm::vec3(0.0f);
                    p.wasThrown = false;
                }
            }
            p.rotationDeg += p.angularVel * subDt;

            // Projectile vs Target (monitoapegar) impact check (works inside AND outside barrier!)
            float speed = glm::length(p.velocity);
            if (speed > 1.15f)
            {
                for (auto& t : gTargets)
                {
                    glm::vec3 rel = p.position - t.position;
                    float cy = std::cos(glm::radians(-t.yaw));
                    float sy = std::sin(glm::radians(-t.yaw));
                    glm::vec3 localP(rel.x * cy - rel.z * sy, rel.y, rel.x * sy + rel.z * cy);

                    glm::vec3 boxCenter(0.0f, t.height * 0.5f, 0.0f);
                    glm::vec3 halfExt(t.halfWidth + 0.06f, t.height * 0.52f, t.halfDepth + 0.14f);
                    if (t.isHit && t.fallAngleDeg > 55.0f)
                    {
                        boxCenter = glm::vec3(0.0f, 0.18f, 0.0f);
                        halfExt = glm::vec3(t.halfWidth + 0.10f, 0.20f, t.height * 0.45f);
                    }

                    glm::vec3 clamped = glm::clamp(localP, boxCenter - halfExt, boxCenter + halfExt);
                    glm::vec3 diff = localP - clamped;
                    float dist2 = glm::dot(diff, diff);

                    if (dist2 < p.radius * p.radius)
                    {
                        glm::vec3 impactDir = glm::normalize(glm::vec3(p.velocity.x, 0.0f, p.velocity.z) + glm::vec3(0.0001f, 0.0f, 0.0f));
                        glm::vec3 audioPos = t.position + glm::vec3(0.0f, 0.55f, 0.0f);

                        p.velocity = -impactDir * (speed * 0.35f) + glm::vec3(0.0f, 1.8f, 0.0f);
                        p.angularVel += glm::vec3(180.0f, -150.0f, 120.0f);
                        p.impactSoundCooldown = 0.25f;

                        if (!t.isHit)
                        {
                            t.isHit = true;
                            t.hitFlashTimer = 1.5f;
                            t.fallAxis = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), impactDir));
                            t.fallSpeedDeg = 220.0f + speed * 26.0f;
                            t.velocity = impactDir * std::clamp(speed * 0.42f, 2.2f, 5.2f) + glm::vec3(0.0f, 1.6f, 0.0f);

                            // Stop target's taunt & play 3D hit + death sounds!
                            gAudio.stopTargetMocking(t.id);
                            gAudio.playTargetHit3D(audioPos, true);

                            int hits = countKnockedTargets();
                            std::cout << "[IMPACTO!] Derribaste objetivo #" << (t.id + 1)
                                      << " con " << p.name << "! (" << hits << "/" << gTargets.size() << ")" << std::endl;

                            if (hits >= static_cast<int>(gTargets.size()) && !gTargets.empty() && !gVictory)
                            {
                                gVictory = true;
                                gVictoryTime = 0.0f;
                                gAudio.playVictory();
                                std::cout << "\n**************************************************" << std::endl;
                                std::cout << "  VICTORIA! Has derribado TODOS los objetivos!" << std::endl;
                                std::cout << "  Presiona [R] para reiniciar la partida." << std::endl;
                                std::cout << "**************************************************\n" << std::endl;
                            }
                        }
                        else
                        {
                            t.velocity += impactDir * 2.0f + glm::vec3(0.0f, 1.0f, 0.0f);
                            t.hitFlashTimer = 0.7f;
                            gAudio.playTargetHit3D(audioPos, false);
                        }
                    }
                }
            }
        }

        // Rescue check: projectiles fly freely past the player barrier, and only rescue if:
        // 1) Fallen into outer void, OR
        // 2) Come to rest in a place inaccessible to the player (outside player barrier or too high)
        float curSpeed = glm::length(p.velocity);
        bool fellIntoVoid = gSceneCollider.bounds.isOutsideWorldVoid(p.position);
        bool restingOutsideBarrier = (!gSceneCollider.bounds.isInsideXZ(p.position, -0.15f) && curSpeed < 0.45f);
        bool restingTooHigh = (p.position.y > gSceneCollider.bounds.maxReachableY && curSpeed < 0.35f);

        if (fellIntoVoid)
        {
            rescueProjectile(p, "fuera del escenario");
        }
        else if (restingOutsideBarrier || restingTooHigh)
        {
            p.stuckTimer += dt;
            if (p.stuckTimer > 2.0f)
                rescueProjectile(p, restingOutsideBarrier ? "inaccesible fuera de barrera" : "inaccesible en altura");
        }
        else
        {
            p.stuckTimer = 0.0f;
        }
    }

    // 7. Projectile-vs-projectile separation + impact sound
    for (size_t i = 0; i < gProjectiles.size(); ++i)
    {
        if (gProjectiles[i].isHeld) continue;
        for (size_t j = i + 1; j < gProjectiles.size(); ++j)
        {
            if (gProjectiles[j].isHeld) continue;
            glm::vec3 d = gProjectiles[j].position - gProjectiles[i].position;
            float dist = glm::length(d);
            float minD = gProjectiles[i].radius + gProjectiles[j].radius;
            if (dist < minD && dist > 1e-4f)
            {
                glm::vec3 n = d / dist;
                float overlap = (minD - dist) * 0.5f;
                gProjectiles[i].position -= n * overlap;
                gProjectiles[j].position += n * overlap;
                glm::vec3 relV = gProjectiles[j].velocity - gProjectiles[i].velocity;
                float vn = glm::dot(relV, n);
                if (vn < 0.0f)
                {
                    if (-vn > 1.8f && gProjectiles[i].impactSoundCooldown <= 0.0f)
                    {
                        glm::vec3 mid = (gProjectiles[i].position + gProjectiles[j].position) * 0.5f;
                        gAudio.playOtherImpact3D(mid, (-vn) / 8.0f);
                        gProjectiles[i].impactSoundCooldown = 0.18f;
                        gProjectiles[j].impactSoundCooldown = 0.18f;
                    }
                    glm::vec3 imp = n * (vn * 0.65f);
                    gProjectiles[i].velocity += imp;
                    gProjectiles[j].velocity -= imp;
                }
            }
        }
    }

    // 8. Update targets: player-facing yaw, periodic 3D mocking audio, and knockdown physics
    for (auto& t : gTargets)
    {
        if (t.hitFlashTimer > 0.0f)
            t.hitFlashTimer = std::max(0.0f, t.hitFlashTimer - dt);

        if (!t.isHit)
        {
            // Always orient front toward player (works inside or outside player's barrier!)
            t.yaw = computeFacingYawToPlayer(t.position, gPlayerFeetPos);

            // Periodic 3D spatialized mocking (moking1..3)
            if (!gVictory && !gDebugMode)
            {
                t.mockTimer -= dt;
                if (t.mockTimer <= 0.0f)
                {
                    int variant = randomInt(0, 2);
                    gAudio.playMocking3D(t.id, variant, t.position + glm::vec3(0.0f, 0.72f, 0.0f));
                    t.mockTimer = randomRange(MOCK_INTERVAL_MIN, MOCK_INTERVAL_MAX);
                }
            }
            continue;
        }

        // Knockdown rotation
        if (t.fallAngleDeg < 86.0f || std::fabs(t.fallSpeedDeg) > 1.0f)
        {
            t.fallSpeedDeg += 340.0f * dt;
            t.fallAngleDeg += t.fallSpeedDeg * dt;
            if (t.fallAngleDeg >= 86.0f)
            {
                t.fallAngleDeg = 86.0f;
                if (t.fallSpeedDeg > 40.0f)
                    t.fallSpeedDeg = -t.fallSpeedDeg * 0.22f;
                else
                    t.fallSpeedDeg = 0.0f;
            }
        }

        // Sliding & falling translation
        if (glm::length(t.velocity) > 0.02f || t.position.y > gSceneCollider.bounds.floorBaseY + 0.05f)
        {
            t.velocity.y += TARGET_GRAVITY * dt;
            glm::vec3 bodyCenter = t.position + glm::vec3(0.0f, 0.16f, 0.0f);
            bodyCenter += t.velocity * dt;
            bool grounded = false;
            gSceneCollider.resolveSphere(bodyCenter, t.velocity, 0.16f, 0.25f, 0.25f, grounded);
            t.position = bodyCenter - glm::vec3(0.0f, 0.16f, 0.0f);
            if (grounded && glm::length(t.velocity) < 0.15f)
                t.velocity = glm::vec3(0.0f);
        }
    }

    // 9. Update pickup aim highlight & victory timer
    gAimedProjectileIdx = findBestPickupProjectile();
    if (gVictory)
        gVictoryTime += dt;
}

// ============================================================
// Rendering Helpers
// ============================================================
void setModelUniforms(Shader& shader, const glm::mat4& modelMat,
                      const glm::vec3& tint = glm::vec3(1.0f),
                      const glm::vec3& glow = glm::vec3(0.0f))
{
    shader.setMat4("model", modelMat);
    glm::mat3 normalMat = glm::mat3(glm::transpose(glm::inverse(modelMat)));
    shader.setMat3("normalMatrix", normalMat);
    shader.setVec3("tintColor", tint);
    shader.setVec3("glowColor", glow);
}

void drawUntexturedPrimitive(Shader& shader, const PrimitiveMesh& prim, const glm::mat4& modelMat,
                             const glm::vec4& baseColor, const glm::vec3& glow)
{
    setModelUniforms(shader, modelMat, glm::vec3(1.0f), glow);
    shader.setVec4("baseColorFactor", baseColor);
    shader.setVec3("emissiveFactor", glm::vec3(0.0f));
    shader.setFloat("metallicFactor", 0.3f);
    shader.setFloat("roughnessFactor", 0.25f);
    shader.setInt("hasBaseColorMap", 0);
    shader.setInt("hasEmissiveMap", 0);
    shader.setInt("isAlphaBlend", 0);
    prim.draw();
}

void setupSceneLighting(Shader& shader, float timeSec)
{
    shader.setVec3("viewPos", gCamera.Position);

    if (gVictory)
    {
        float pulse = 0.5f + 0.5f * std::sin(timeSec * 3.5f);
        shader.setVec3("skyAmbient", glm::vec3(0.45f, 0.42f, 0.28f) + glm::vec3(0.15f * pulse, 0.12f * pulse, 0.04f));
        shader.setVec3("groundAmbient", glm::vec3(0.24f, 0.20f, 0.12f));

        shader.setVec3("dirLight.direction", glm::vec3(-0.35f, -0.85f, -0.35f));
        shader.setVec3("dirLight.ambient",   glm::vec3(0.18f, 0.16f, 0.10f));
        shader.setVec3("dirLight.diffuse",   glm::vec3(1.25f, 1.05f, 0.72f));
        shader.setVec3("dirLight.specular",  glm::vec3(1.00f, 0.90f, 0.55f));

        const glm::vec3 colors[4] = {
            { 1.8f, 1.35f, 0.2f },
            { 0.2f, 1.65f, 0.7f },
            { 0.3f, 1.15f, 1.9f },
            { 1.7f, 0.65f, 0.3f }
        };
        for (int i = 0; i < 4; ++i)
        {
            float ang = timeSec * 1.4f + i * 1.570796f;
            glm::vec3 lp(1.0f + std::cos(ang) * 4.5f, 5.2f + std::sin(timeSec * 2.5f + i) * 0.5f, -3.0f + std::sin(ang) * 4.5f);
            std::string pre = "pointLights[" + std::to_string(i) + "].";
            shader.setInt(pre + "enabled", 1);
            shader.setVec3(pre + "position", lp);
            shader.setVec3(pre + "ambient", colors[i] * 0.12f);
            shader.setVec3(pre + "diffuse", colors[i] * 1.1f);
            shader.setVec3(pre + "specular", colors[i] * 0.6f);
            shader.setFloat(pre + "constant", 1.0f);
            shader.setFloat(pre + "linear", 0.09f);
            shader.setFloat(pre + "quadratic", 0.025f);
        }
    }
    else
    {
        shader.setVec3("skyAmbient", glm::vec3(0.36f, 0.42f, 0.52f));
        shader.setVec3("groundAmbient", glm::vec3(0.26f, 0.19f, 0.13f));

        shader.setVec3("dirLight.direction", glm::vec3(-0.45f, -0.82f, -0.35f));
        shader.setVec3("dirLight.ambient",   glm::vec3(0.10f, 0.09f, 0.08f));
        shader.setVec3("dirLight.diffuse",   glm::vec3(1.15f, 1.05f, 0.90f));
        shader.setVec3("dirLight.specular",  glm::vec3(0.75f, 0.70f, 0.60f));

        const glm::vec3 lanternPos[4] = {
            {  4.5f, 5.2f, -2.5f },
            {  0.5f, 5.2f, -6.8f },
            { -2.8f, 5.0f, -2.5f },
            {  2.5f, 4.8f,  1.2f }
        };
        for (int i = 0; i < 4; ++i)
        {
            std::string pre = "pointLights[" + std::to_string(i) + "].";
            shader.setInt(pre + "enabled", 1);
            shader.setVec3(pre + "position", lanternPos[i]);
            shader.setVec3(pre + "ambient", glm::vec3(0.05f, 0.04f, 0.03f));
            shader.setVec3(pre + "diffuse", glm::vec3(0.55f, 0.44f, 0.30f));
            shader.setVec3(pre + "specular", glm::vec3(0.35f, 0.30f, 0.22f));
            shader.setFloat(pre + "constant", 1.0f);
            shader.setFloat(pre + "linear", 0.14f);
            shader.setFloat(pre + "quadratic", 0.045f);
        }
    }
}

void renderHudOverlay(float /*currentFrame*/)
{
    gHud.begin(gWindowW, gWindowH);

    // Top-Left: ONLY the numeric objective counter (X/Y) without any background box
    int hits = countKnockedTargets();
    int total = static_cast<int>(gTargets.size());
    std::string counterText = std::to_string(hits) + "/" + std::to_string(total);

    glm::vec4 counterCol = gVictory ? glm::vec4(1.0f, 0.90f, 0.25f, 1.0f) : glm::vec4(1.0f, 1.0f, 1.0f, 1.0f);
    gHud.drawText(24.0f, 20.0f, counterText, 48.0f, counterCol);

    // Center Crosshair (no charge bar; 3D animation handles charge feedback)
    glm::vec4 crossCol(1.0f, 1.0f, 1.0f, 0.90f);
    float crossHalf = 8.0f;
    if (gVictory)
    {
        crossCol = glm::vec4(1.0f, 0.88f, 0.20f, 1.0f);
        crossHalf = 10.0f;
    }
    else if (gDebugMode)
    {
        crossCol = glm::vec4(0.15f, 0.95f, 1.0f, 1.0f);
        crossHalf = 10.0f;
    }
    else if (gIsChargingThrow)
    {
        crossCol = (gThrowCharge >= 1.0f) ? glm::vec4(0.25f, 0.72f, 1.0f, 1.0f)
                                          : glm::vec4(1.0f, 0.90f, 0.15f, 1.0f);
        crossHalf = 9.0f + 4.0f * gThrowCharge;
    }
    else if (gHeldProjectileIdx != -1)
    {
        crossCol = glm::vec4(1.0f, 0.82f, 0.30f, 0.95f);
        crossHalf = 9.0f;
    }
    else if (gAimedProjectileIdx != -1)
    {
        crossCol = glm::vec4(0.25f, 1.0f, 0.38f, 1.0f);
        crossHalf = 11.0f;
    }
    gHud.drawCrosshair(crossHalf, 2.0f, crossCol);

    gHud.end();
}

// ============================================================
// Main Entry Point
// ============================================================
int main()
{
    if (!glfwInit())
    {
        std::cerr << "Error al inicializar GLFW" << std::endl;
        return -1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES, 4);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif

    // Clean window title with NO controls text
    GLFWwindow* window = glfwCreateWindow(INIT_WINDOW_W, INIT_WINDOW_H, "Proyecto 3D", nullptr, nullptr);
    if (!window)
    {
        std::cerr << "Error al crear la ventana GLFW" << std::endl;
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress)))
    {
        std::cerr << "Error al inicializar GLAD" << std::endl;
        glfwTerminate();
        return -1;
    }

    glfwSetFramebufferSizeCallback(window, FramebufferSizeCallback);
    glfwSetCursorPosCallback(window, MouseCallback);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_MULTISAMPLE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_CULL_FACE);

    std::string vsPath = Model::resolveFilePath("VertexShader.vs");
    std::string fsPath = Model::resolveFilePath("FragmentShader.fs");
    if (vsPath.empty() || fsPath.empty())
    {
        std::cerr << "ERROR: No se encontraron VertexShader.vs / FragmentShader.fs" << std::endl;
        glfwTerminate();
        return -1;
    }
    Shader shader(vsPath.c_str(), fsPath.c_str());

    // Initialize 3D audio engine & start looping background music
    gAudio.init();
    gAudio.startBackgroundMusic();

    // Load 3D GLB scenario with full triangle collision mesh
    std::cout << "[Init] Cargando escenario Modelos/modeloEcenario.glb ..." << std::endl;
    if (!gScenarioModel.load("Modelos/modeloEcenario.glb", ModelPivotMode::None, true))
    {
        std::cerr << "ERROR CRITICO: No se pudo cargar Modelos/modeloEcenario.glb" << std::endl;
        gAudio.shutdown();
        glfwTerminate();
        return -1;
    }
    gSceneCollider.build(gScenarioModel.collisionTriangles, 0.5f);

    // Load target model (monitoapegar.glb)
    std::cout << "[Init] Cargando objetivo Modelos/monitoapegar.glb ..." << std::endl;
    gTargetModel.load("Modelos/monitoapegar.glb", ModelPivotMode::BottomCenterXZ, false);

    // Load spawns configuration (JSON) or fall back to verified defaults
    gConfigWritePath = SpawnsConfig::resolveConfigPathForWrite();
    std::string cfgReadPath = SpawnsConfig::resolveConfigPathForRead();
    if (!cfgReadPath.empty() && gConfig.loadFromFile(cfgReadPath))
    {
        std::cout << "[Init] Usando coordenadas registradas de " << cfgReadPath << std::endl;
    }
    else
    {
        std::cout << "[Init] No se encontro spawns_config.json; usando coordenadas por defecto." << std::endl;
        gConfig = SpawnsConfig::createDefault();
        gConfig.saveToFile(gConfigWritePath);
    }

    rebuildEntitiesFromConfig(true);

    PrimitiveMesh beaconMesh;
    beaconMesh.createOctahedron();

    gHud.init();

    float lastFrame = static_cast<float>(glfwGetTime());

    while (!glfwWindowShouldClose(window))
    {
        float currentFrame = static_cast<float>(glfwGetTime());
        float dt = currentFrame - lastFrame;
        lastFrame = currentFrame;

        processInput(window, dt);
        updateSimulation(dt, currentFrame);

        if (gVictory)
        {
            float p = 0.5f + 0.5f * std::sin(gVictoryTime * 2.2f);
            glClearColor(0.24f + 0.16f * p, 0.42f + 0.14f * p, 0.62f + 0.10f * p, 1.0f);
        }
        else if (gDebugMode)
        {
            glClearColor(0.25f, 0.36f, 0.46f, 1.0f);
        }
        else
        {
            glClearColor(0.45f, 0.68f, 0.90f, 1.0f);
        }
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        shader.use();

        glm::mat4 view = gCamera.GetViewMatrix();
        glm::mat4 projection = glm::perspective(glm::radians(gCamera.Fov),
                                                static_cast<float>(gWindowW) / static_cast<float>(gWindowH),
                                                0.06f, 120.0f);
        shader.setMat4("view", view);
        shader.setMat4("projection", projection);
        setupSceneLighting(shader, currentFrame);

        // 1. Draw Scenario (modeloEcenario.glb)
        glm::vec3 sceneTint = gVictory ? glm::vec3(1.06f, 1.03f, 0.94f) : glm::vec3(1.0f);
        setModelUniforms(shader, glm::mat4(1.0f), sceneTint, glm::vec3(0.0f));
        gScenarioModel.Draw(shader);

        // 2. Draw Targets (monitoapegar.glb)
        for (const auto& t : gTargets)
        {
            glm::mat4 model(1.0f);
            glm::vec3 drawPos = t.position;
            float drawScale = t.scale;
            float extraSpin = 0.0f;

            glm::vec3 tint(1.0f);
            glm::vec3 glow(0.0f);

            if (gVictory)
            {
                float wave = std::sin(gVictoryTime * 4.0f + t.id * 1.1f);
                drawPos.y += 0.28f + 0.10f * wave;
                drawScale *= (1.08f + 0.08f * wave);
                extraSpin = gVictoryTime * 110.0f + t.id * 45.0f;
                tint = glm::vec3(1.15f, 1.05f, 0.65f);
                glow = glm::vec3(0.35f, 0.28f, 0.05f) * (0.65f + 0.35f * wave);
            }
            else if (t.isHit)
            {
                tint = glm::vec3(0.65f, 1.05f, 0.72f);
                if (t.hitFlashTimer > 0.0f)
                {
                    float f = t.hitFlashTimer / 1.5f;
                    glow = glm::vec3(0.95f, 0.60f, 0.10f) * f;
                }
            }

            model = glm::translate(model, drawPos);
            if (gVictory)
            {
                model = glm::rotate(model, glm::radians(t.yaw + extraSpin), glm::vec3(0.0f, 1.0f, 0.0f));
            }
            else
            {
                if (t.isHit && t.fallAngleDeg > 0.01f)
                    model = glm::rotate(model, glm::radians(t.fallAngleDeg), t.fallAxis);
                model = glm::rotate(model, glm::radians(t.yaw), glm::vec3(0.0f, 1.0f, 0.0f));
            }
            model = glm::scale(model, glm::vec3(drawScale));

            setModelUniforms(shader, model, tint, glow);
            gTargetModel.Draw(shader);
        }

        // 3. Draw Throwable Projectiles (objecto1..objecto8) with Yellow -> Blue charge glow & scale
        for (const auto& p : gProjectiles)
        {
            if (!p.model || !p.model->loaded) continue;

            glm::mat4 model(1.0f);
            glm::vec3 drawPos = p.position;
            float drawScale = p.scale;
            glm::vec3 tint(1.0f);
            glm::vec3 glow(0.0f);

            if (p.isHeld && gIsChargingThrow)
            {
                if (gThrowCharge >= 1.0f)
                {
                    // 100% charged: larger pulsing size + bright BLUE glow!
                    float pulse = 0.5f + 0.5f * std::sin(currentFrame * 14.0f);
                    drawScale *= (1.24f + 0.04f * pulse);
                    tint = glm::vec3(0.55f, 0.88f, 1.45f);
                    glow = glm::vec3(0.06f, 0.45f, 1.15f) * (0.78f + 0.22f * pulse);
                }
                else
                {
                    // Charging (0% -> 99%): grows slightly + glows YELLOW!
                    drawScale *= (1.0f + 0.22f * gThrowCharge);
                    tint = glm::mix(glm::vec3(1.0f), glm::vec3(1.30f, 1.22f, 0.42f), gThrowCharge);
                    glow = glm::vec3(0.95f, 0.82f, 0.05f) * (0.30f + 0.70f * gThrowCharge);
                }
            }
            else if (p.id == gAimedProjectileIdx && !p.isHeld)
            {
                float pulse = 0.5f + 0.5f * std::sin(currentFrame * 7.0f);
                tint = glm::vec3(1.15f, 1.20f, 1.05f);
                glow = glm::vec3(0.18f, 0.45f, 0.18f) * (0.5f + 0.5f * pulse);
                drawScale *= (1.03f + 0.03f * pulse);
            }
            else if (p.rescueFlashTimer > 0.0f)
            {
                glow = glm::vec3(0.15f, 0.45f, 0.85f) * (p.rescueFlashTimer / 1.2f);
            }
            else if (gVictory && !p.isHeld)
            {
                float wave = std::sin(gVictoryTime * 4.5f + p.id * 0.9f);
                drawPos.y += 0.18f + 0.08f * wave;
                glow = glm::vec3(0.25f, 0.20f, 0.04f);
            }

            model = glm::translate(model, drawPos);
            model = glm::rotate(model, glm::radians(p.rotationDeg.y + (gVictory ? gVictoryTime * 90.0f : 0.0f)), glm::vec3(0.0f, 1.0f, 0.0f));
            model = glm::rotate(model, glm::radians(p.rotationDeg.x), glm::vec3(1.0f, 0.0f, 0.0f));
            model = glm::rotate(model, glm::radians(p.rotationDeg.z), glm::vec3(0.0f, 0.0f, 1.0f));
            model = glm::scale(model, glm::vec3(drawScale));

            setModelUniforms(shader, model, tint, glow);
            p.model->Draw(shader);
        }

        // 4. Victory 3D Celebration Beacons
        if (gVictory)
        {
            for (int i = 0; i < 5; ++i)
            {
                float ang = gVictoryTime * 1.6f + i * (6.283185f / 5.0f);
                float r = (i == 0) ? 0.0f : 1.6f;
                float yOff = (i == 0) ? (5.4f + 0.25f * std::sin(gVictoryTime * 3.0f))
                                      : (4.9f + 0.20f * std::sin(gVictoryTime * 4.0f + i));
                glm::vec3 pos(4.2f + std::cos(ang) * r, yOff, -3.5f + std::sin(ang) * r);
                float sc = (i == 0) ? (0.48f + 0.08f * std::sin(gVictoryTime * 5.0f)) : 0.22f;

                glm::mat4 m(1.0f);
                m = glm::translate(m, pos);
                m = glm::rotate(m, gVictoryTime * 2.2f + i, glm::vec3(0.3f, 1.0f, 0.2f));
                m = glm::scale(m, glm::vec3(sc));

                glm::vec4 col = (i % 2 == 0) ? glm::vec4(1.0f, 0.85f, 0.15f, 1.0f)
                                             : glm::vec4(0.25f, 1.0f, 0.55f, 1.0f);
                drawUntexturedPrimitive(shader, beaconMesh, m, col, glm::vec3(col) * 0.65f);
            }
        }

        // 5. Debug Mode 3D Placement Marker & Existing Spawn Pins
        if (gDebugMode)
        {
            float pulse = 0.5f + 0.5f * std::sin(currentFrame * 6.0f);
            glm::mat4 m(1.0f);
            m = glm::translate(m, gDebugAimPoint + glm::vec3(0.0f, 0.18f + 0.05f * pulse, 0.0f));
            m = glm::rotate(m, currentFrame * 2.5f, glm::vec3(0.0f, 1.0f, 0.0f));
            m = glm::scale(m, glm::vec3(0.10f, 0.16f, 0.10f));
            drawUntexturedPrimitive(shader, beaconMesh, m,
                                    glm::vec4(0.1f, 0.95f, 1.0f, 1.0f),
                                    glm::vec3(0.1f, 0.75f, 0.9f));

            for (const auto& t : gTargets)
            {
                glm::mat4 tm(1.0f);
                tm = glm::translate(tm, t.spawnPos + glm::vec3(0.0f, 1.15f, 0.0f));
                tm = glm::scale(tm, glm::vec3(0.07f, 0.10f, 0.07f));
                drawUntexturedPrimitive(shader, beaconMesh, tm,
                                        glm::vec4(1.0f, 0.35f, 0.15f, 1.0f),
                                        glm::vec3(0.6f, 0.2f, 0.05f));
            }
            for (const auto& p : gProjectiles)
            {
                glm::mat4 pm(1.0f);
                pm = glm::translate(pm, p.spawnPos + glm::vec3(0.0f, 0.38f, 0.0f));
                pm = glm::scale(pm, glm::vec3(0.05f, 0.08f, 0.05f));
                drawUntexturedPrimitive(shader, beaconMesh, pm,
                                        glm::vec4(0.2f, 1.0f, 0.35f, 1.0f),
                                        glm::vec3(0.1f, 0.5f, 0.2f));
            }
        }

        // 6. 2D HUD Overlay (Objective X/Y counter, Controls, Crosshair, Charge bar)
        renderHudOverlay(currentFrame);

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    beaconMesh.destroy();
    gHud.destroy();
    gAudio.shutdown();
    glfwTerminate();
    return 0;
}
