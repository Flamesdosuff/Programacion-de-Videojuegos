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

// ============================================================
// Global Constants (easily configurable)
// ============================================================
constexpr unsigned int INIT_WINDOW_W = 1280;
constexpr unsigned int INIT_WINDOW_H = 720;

constexpr float PLAYER_EYE_HEIGHT   = 0.90f;
constexpr float PLAYER_RADIUS       = 0.24f;
constexpr float PLAYER_HEIGHT       = 1.00f;
constexpr float PLAYER_WALK_SPEED   = 3.40f;
constexpr float PLAYER_SPRINT_SPEED = 5.00f;
constexpr float PLAYER_JUMP_SPEED   = 5.60f;

constexpr float PICKUP_RANGE        = 2.35f;
constexpr float HOLD_DISTANCE       = 0.80f;
constexpr float THROW_SPEED         = 9.80f;
constexpr float THROW_UPWARD_BOOST  = 1.60f;
constexpr float PROJECTILE_GRAVITY  = -18.0f;
constexpr float TARGET_GRAVITY      = -18.0f;

// ============================================================
// Runtime Entities
// ============================================================
struct ThrowableEntity
{
    int id = 0;
    std::string modelPath;
    std::string name;
    Model* model = nullptr;

    glm::vec3 spawnPos  = glm::vec3(0.0f);
    glm::vec3 position  = glm::vec3(0.0f);
    glm::vec3 velocity  = glm::vec3(0.0f);
    glm::vec3 angularVel = glm::vec3(0.0f);
    glm::vec3 rotationDeg = glm::vec3(0.0f);

    float scale  = 0.70f;
    float radius = 0.14f;

    bool isHeld     = false;
    bool isGrounded = false;
    bool wasThrown  = false;
    float stuckTimer = 0.0f;
    float rescueFlashTimer = 0.0f;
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

    // Local bounding info (bottom-centered pivot)
    float halfWidth  = 0.22f;
    float height     = 0.90f;
    float halfDepth  = 0.14f;
};

// ============================================================
// Simple Procedural 3D Beacon/Diamond & 2D Crosshair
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

struct CrosshairRenderer
{
    unsigned int shaderProgram = 0;
    unsigned int VAO = 0, VBO = 0;

    void init()
    {
        const char* vsSrc = R"(
            #version 330 core
            layout (location = 0) in vec2 aPos;
            uniform vec2 uScale;
            void main() {
                gl_Position = vec4(aPos * uScale, 0.0, 1.0);
            }
        )";
        const char* fsSrc = R"(
            #version 330 core
            out vec4 FragColor;
            uniform vec4 uColor;
            void main() {
                FragColor = uColor;
            }
        )";

        unsigned int vs = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(vs, 1, &vsSrc, nullptr);
        glCompileShader(vs);

        unsigned int fs = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(fs, 1, &fsSrc, nullptr);
        glCompileShader(fs);

        shaderProgram = glCreateProgram();
        glAttachShader(shaderProgram, vs);
        glAttachShader(shaderProgram, fs);
        glLinkProgram(shaderProgram);
        glDeleteShader(vs);
        glDeleteShader(fs);

        const float verts[] = {
            -1.0f,  0.0f,  1.0f,  0.0f,
             0.0f, -1.0f,  0.0f,  1.0f
        };
        glGenVertexArrays(1, &VAO);
        glGenBuffers(1, &VBO);
        glBindVertexArray(VAO);
        glBindBuffer(GL_ARRAY_BUFFER, VBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
        glBindVertexArray(0);
    }

    void draw(int winW, int winH, float pixelSize, const glm::vec4& color) const
    {
        if (shaderProgram == 0 || winW <= 0 || winH <= 0) return;
        glDisable(GL_DEPTH_TEST);
        glUseProgram(shaderProgram);
        glUniform2f(glGetUniformLocation(shaderProgram, "uScale"),
                    pixelSize / static_cast<float>(winW),
                    pixelSize / static_cast<float>(winH));
        glUniform4f(glGetUniformLocation(shaderProgram, "uColor"), color.r, color.g, color.b, color.a);
        glBindVertexArray(VAO);
        glLineWidth(2.0f);
        glDrawArrays(GL_LINES, 0, 4);
        glBindVertexArray(0);
        glEnable(GL_DEPTH_TEST);
    }

    void destroy()
    {
        if (VBO) { glDeleteBuffers(1, &VBO); VBO = 0; }
        if (VAO) { glDeleteVertexArrays(1, &VAO); VAO = 0; }
        if (shaderProgram) { glDeleteProgram(shaderProgram); shaderProgram = 0; }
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
bool gPlayerGrounded = true;

bool gFirstMouse = true;
float gLastMouseX = INIT_WINDOW_W * 0.5f;
float gLastMouseY = INIT_WINDOW_H * 0.5f;
bool gCursorCaptured = true;

// Models & physics
Model gScenarioModel;
Model gTargetModel;
std::unordered_map<std::string, std::unique_ptr<Model>> gProjectileModels;
SceneCollider gSceneCollider;

// Config & entities
SpawnsConfig gConfig;
std::string gConfigWritePath;
std::vector<ThrowableEntity> gProjectiles;
std::vector<TargetEntity> gTargets;

int gHeldProjectileIdx = -1;
int gAimedProjectileIdx = -1;

// Game progression
bool gVictory = false;
float gVictoryTime = 0.0f;

// Debug spawn registration mode
bool gDebugMode = false;
bool gDebugFreeFly = false;
int gDebugProjSlot = 0;
glm::vec3 gDebugAimPoint(0.0f);
bool gDebugAimValid = false;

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
    // Use geometric average of dimensions so elongated objects (bat/racket) still feel balanced
    float avg = (sz.x + sz.y + sz.z) / 3.0f;
    return std::clamp(avg * 0.48f, 0.09f, 0.24f);
}

void rebuildEntitiesFromConfig(bool resetPlayer = true)
{
    gHeldProjectileIdx = -1;
    gAimedProjectileIdx = -1;
    gVictory = false;
    gVictoryTime = 0.0f;

    if (resetPlayer)
    {
        gPlayerFeetPos = gConfig.player.position;
        gSceneCollider.bounds.clampXZ(gPlayerFeetPos, PLAYER_RADIUS);
        float fy = gSceneCollider.bounds.floorBaseY;
        if (gSceneCollider.sampleFloorHeight(gPlayerFeetPos.x, gPlayerFeetPos.z, gPlayerFeetPos.y + 0.2f, 0.5f, fy))
            gPlayerFeetPos.y = fy;
        gPlayerVelocity = glm::vec3(0.0f);
        gCamera.SetAngles(gConfig.player.yaw, -5.0f);
        gCamera.Position = gPlayerFeetPos + glm::vec3(0.0f, PLAYER_EYE_HEIGHT, 0.0f);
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

    // Build targets (respecting configured targetCount when available, or full targets list)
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
        t.spawnYaw = td.yaw;
        t.yaw = td.yaw;

        glm::vec3 sp = td.position;
        float fy = sp.y;
        if (gSceneCollider.sampleFloorHeight(sp.x, sp.z, sp.y + 0.3f, 0.5f, fy))
            sp.y = fy;
        t.spawnPos = glm::vec3(sp.x, fy, sp.z);
        t.position = t.spawnPos;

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
        if (cosAngle < 0.80f) continue; // ~36 deg cone around crosshair

        // Score prefers objects closest to crosshair center and nearest to player
        float score = (1.0f - cosAngle) * 4.5f + dist * 0.35f;
        if (score < bestScore)
        {
            bestScore = score;
            bestIdx = static_cast<int>(i);
        }
    }
    return bestIdx;
}

void printControlsHelp()
{
    std::cout << "\n============================================================" << std::endl;
    std::cout << "  PROYECTO 3D - LANZAMIENTO DE OBJETOS Y FISICAS (.GLB)" << std::endl;
    std::cout << "============================================================" << std::endl;
    std::cout << "  MOVIMIENTO Y CAMARA (Primera Persona):" << std::endl;
    std::cout << "    Mouse / Flechas : Girar camara (independiente del movimiento)" << std::endl;
    std::cout << "    W / A / S / D   : Desplazarse en el plano XZ (con gravedad)" << std::endl;
    std::cout << "    Shift           : Correr | Espacio : Saltar" << std::endl;
    std::cout << "    Rueda Mouse     : Zoom FOV" << std::endl;
    std::cout << "  MECANICA DE JUEGO:" << std::endl;
    std::cout << "    E / Click Izq   : Tomar objeto lanzable cercano" << std::endl;
    std::cout << "    Click Izq / F   : Lanzar objeto en direccion de la camara" << std::endl;
    std::cout << "    Q / Click Der   : Soltar objeto suavemente" << std::endl;
    std::cout << "    V               : Rescatar objetos lanzables a su spawn" << std::endl;
    std::cout << "    R               : Reiniciar partida completa" << std::endl;
    std::cout << "  MODO DEBUG (Registro de Coordenadas de Spawn):" << std::endl;
    std::cout << "    F1 o B          : Activar / Desactivar Modo Debug" << std::endl;
    std::cout << "    1..8 (en Debug) : Elegir ranura objecto1..objecto8" << std::endl;
    std::cout << "    P    (en Debug) : Registrar spawn de objeto en punto apuntado" << std::endl;
    std::cout << "    T    (en Debug) : Registrar spawn de objetivo (monitoapegar)" << std::endl;
    std::cout << "    BackSpace       : Eliminar ultimo objetivo registrado" << std::endl;
    std::cout << "    U    (en Debug) : Registrar spawn inicial del jugador" << std::endl;
    std::cout << "    N    (en Debug) : Activar/Desactivar vuelo libre en Debug" << std::endl;
    std::cout << "    G    (en Debug) : Guardar coordenadas en spawns_config.json" << std::endl;
    std::cout << "    L    (en Debug) : Recargar spawns_config.json" << std::endl;
    std::cout << "  OTROS:" << std::endl;
    std::cout << "    Tab             : Liberar / Capturar cursor del mouse" << std::endl;
    std::cout << "    Esc             : Salir" << std::endl;
    std::cout << "============================================================\n" << std::endl;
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

void ScrollCallback(GLFWwindow* /*window*/, double /*xoffset*/, double yoffset)
{
    if (!gCursorCaptured) return;
    gCamera.ProcessMouseScroll(static_cast<float>(yoffset));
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

    // Arrow keys allow camera look rotation even without a mouse
    const float keyLookSpeed = 95.0f * dt;
    if (glfwGetKey(window, GLFW_KEY_LEFT) == GLFW_PRESS)  gCamera.ProcessLookRotation(-keyLookSpeed, 0.0f);
    if (glfwGetKey(window, GLFW_KEY_RIGHT) == GLFW_PRESS) gCamera.ProcessLookRotation( keyLookSpeed, 0.0f);
    if (glfwGetKey(window, GLFW_KEY_UP) == GLFW_PRESS)    gCamera.ProcessLookRotation(0.0f,  keyLookSpeed);
    if (glfwGetKey(window, GLFW_KEY_DOWN) == GLFW_PRESS)  gCamera.ProcessLookRotation(0.0f, -keyLookSpeed);

    // Toggle Debug Mode (F1 or B)
    if (gInput.keyJustPressed(window, GLFW_KEY_F1) || gInput.keyJustPressed(window, GLFW_KEY_B))
    {
        gDebugMode = !gDebugMode;
        if (!gDebugMode)
        {
            gDebugFreeFly = false;
            std::cout << "[DEBUG] Modo Debug DESACTIVADO (juego normal con gravedad y colisiones)." << std::endl;
        }
        else
        {
            std::cout << "\n[DEBUG] Modo Debug ACTIVADO." << std::endl;
            std::cout << "  Apunta al piso y presiona [P] para objeto (" << (gDebugProjSlot + 1) << "/8), "
                      << "[T] para objetivo monitoapegar, [U] para jugador, [G] para guardar JSON, [N] vuelo libre." << std::endl;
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
        if (gHeldProjectileIdx != -1)
        {
            gProjectiles[gHeldProjectileIdx].isHeld = false;
            gHeldProjectileIdx = -1;
        }
        for (auto& p : gProjectiles)
            rescueProjectile(p, "rescate manual [V]");
    }

    // Player movement strictly in XZ plane (independent of camera pitch!)
    glm::vec3 moveDir(0.0f);
    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) moveDir += gCamera.FlatFront;
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) moveDir -= gCamera.FlatFront;
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) moveDir += gCamera.FlatRight;
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) moveDir -= gCamera.FlatRight;

    float moveSpeed = (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS) ? PLAYER_SPRINT_SPEED : PLAYER_WALK_SPEED;

    if (gDebugMode && gDebugFreeFly)
    {
        glm::vec3 flyDir(0.0f);
        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) flyDir += gCamera.Front;
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) flyDir -= gCamera.Front;
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) flyDir += gCamera.Right;
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) flyDir -= gCamera.Right;
        if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS) flyDir += glm::vec3(0.0f, 1.0f, 0.0f);
        if (glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS) flyDir -= glm::vec3(0.0f, 1.0f, 0.0f);
        if (glm::length(flyDir) > 0.001f)
            gPlayerFeetPos += glm::normalize(flyDir) * (moveSpeed * 1.4f) * dt;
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

        if (gInput.keyJustPressed(window, GLFW_KEY_SPACE) && gPlayerGrounded)
        {
            gPlayerVelocity.y = PLAYER_JUMP_SPEED;
            gPlayerGrounded = false;
        }
    }

    // Grab / Throw / Drop mechanics
    bool pressGrab  = gInput.keyJustPressed(window, GLFW_KEY_E);
    bool pressThrow = gInput.keyJustPressed(window, GLFW_KEY_F);
    bool pressDrop  = gInput.keyJustPressed(window, GLFW_KEY_Q);
    bool leftClick  = gCursorCaptured && gInput.mouseJustPressed(window, GLFW_MOUSE_BUTTON_LEFT);
    bool rightClick = gCursorCaptured && gInput.mouseJustPressed(window, GLFW_MOUSE_BUTTON_RIGHT);

    if (gHeldProjectileIdx == -1)
    {
        // Try grabbing aimed throwable
        if (pressGrab || leftClick)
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
                std::cout << "[Jugador] Tomaste: " << p.name << std::endl;
            }
        }
    }
    else
    {
        auto& held = gProjectiles[gHeldProjectileIdx];
        if (pressThrow || leftClick)
        {
            // Throw with clear initial velocity along camera aim
            held.isHeld = false;
            held.wasThrown = true;
            held.isGrounded = false;
            held.stuckTimer = 0.0f;
            held.velocity = gCamera.Front * THROW_SPEED + glm::vec3(0.0f, THROW_UPWARD_BOOST, 0.0f)
                          + glm::vec3(gPlayerVelocity.x, 0.0f, gPlayerVelocity.z) * 0.35f;
            held.angularVel = glm::vec3(260.0f, 140.0f, 90.0f);
            std::cout << "[Jugador] Lanzaste: " << held.name << std::endl;
            gHeldProjectileIdx = -1;
        }
        else if (pressDrop || rightClick || pressGrab)
        {
            // Gently release in front of player
            held.isHeld = false;
            held.wasThrown = false;
            held.velocity = gCamera.FlatFront * 1.4f + glm::vec3(0.0f, 0.4f, 0.0f);
            held.angularVel = glm::vec3(0.0f);
            std::cout << "[Jugador] Soltaste: " << held.name << std::endl;
            gHeldProjectileIdx = -1;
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

        // Select projectile slot 1..8
        for (int k = 0; k < 8; ++k)
        {
            if (gInput.keyJustPressed(window, GLFW_KEY_1 + k))
            {
                gDebugProjSlot = k;
                std::cout << "[DEBUG] Ranura de proyectil seleccionada: objecto" << (k + 1) << ".glb" << std::endl;
            }
        }

        // Register projectile spawn at aimed point (P)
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

        // Register target (monitoapegar) spawn at aimed point (T)
        if (gInput.keyJustPressed(window, GLFW_KEY_T))
        {
            glm::vec3 pt = gDebugAimValid ? gDebugAimPoint : gPlayerFeetPos;
            // Face the newly placed target toward the player
            glm::vec2 toPlayer(gPlayerFeetPos.x - pt.x, gPlayerFeetPos.z - pt.z);
            float yawDeg = glm::degrees(std::atan2(toPlayer.x, toPlayer.y));

            bool shiftHeld = (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ||
                              glfwGetKey(window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS);
            if (shiftHeld)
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

        // Remove last target (Backspace)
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

        // Register Player Spawn (U)
        if (gInput.keyJustPressed(window, GLFW_KEY_U))
        {
            gConfig.player.position = gPlayerFeetPos;
            gConfig.player.yaw = gCamera.Yaw;
            std::cout << std::fixed << std::setprecision(3)
                      << "[DEBUG] Registrado spawn de JUGADOR: "
                      << "{ \"x\": " << gPlayerFeetPos.x << ", \"y\": " << gPlayerFeetPos.y
                      << ", \"z\": " << gPlayerFeetPos.z << ", \"yaw\": " << gCamera.Yaw << " }" << std::endl;
        }

        // Save config to JSON (G)
        if (gInput.keyJustPressed(window, GLFW_KEY_G))
        {
            gConfig.saveToFile(gConfigWritePath);
            // Also mirror to local working dir if writing to parent path
            if (gConfigWritePath != "spawns_config.json")
                gConfig.saveToFile("spawns_config.json");
        }

        // Reload config from JSON (L)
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
void updateSimulation(float dt)
{
    // Clamp dt to keep physics stable on window drag / hiccups
    dt = std::min(dt, 0.05f);

    // 1. Build solid obstacle list for standing targets so player cannot knock them over by walking
    std::vector<SolidCylinderObstacle> solidTargets;
    solidTargets.reserve(gTargets.size());
    for (const auto& t : gTargets)
    {
        if (!t.isHit)
        {
            solidTargets.push_back({ t.position, std::max(t.halfWidth, t.halfDepth) + 0.08f, t.height });
        }
    }

    // 2. Player physics & collision
    if (!(gDebugMode && gDebugFreeFly))
    {
        gSceneCollider.resolvePlayer(gPlayerFeetPos, gPlayerVelocity,
                                     PLAYER_RADIUS, PLAYER_HEIGHT, dt,
                                     solidTargets, gPlayerGrounded);
    }
    gCamera.Position = gPlayerFeetPos + glm::vec3(0.0f, PLAYER_EYE_HEIGHT, 0.0f);

    // 3. Update Debug Mode aim raycast marker
    if (gDebugMode)
    {
        glm::vec3 hitPos, hitNorm;
        float hitDist = 0.0f;
        if (gSceneCollider.raycast(gCamera.Position, gCamera.Front, 18.0f, hitPos, hitNorm, hitDist))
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

    // 4. Update held projectile position smoothly in front of camera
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

        glm::vec3 targetHoldPos = gCamera.Position
                                + gCamera.Front * safeHoldDist
                                + gCamera.Right * 0.22f
                                - gCamera.Up * 0.16f;
        held.position = glm::mix(held.position, targetHoldPos, std::min(1.0f, dt * 22.0f));
        held.rotationDeg = glm::vec3(0.0f, -gCamera.Yaw - 90.0f, 0.0f);
    }

    // 5. Sub-stepped physics for free projectiles (prevents tunneling through thin targets/walls!)
    const int subSteps = 3;
    const float subDt = dt / static_cast<float>(subSteps);

    for (auto& p : gProjectiles)
    {
        if (p.rescueFlashTimer > 0.0f)
            p.rescueFlashTimer = std::max(0.0f, p.rescueFlashTimer - dt);

        if (p.isHeld) continue;

        for (int s = 0; s < subSteps; ++s)
        {
            p.velocity.y += PROJECTILE_GRAVITY * subDt;
            p.velocity *= (1.0f - 0.18f * subDt); // light air drag
            p.position += p.velocity * subDt;

            bool grounded = false;
            gSceneCollider.resolveSphere(p.position, p.velocity, p.radius, 0.48f, 0.14f, grounded);
            p.isGrounded = grounded;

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

            // Projectile vs Target (monitoapegar) impact check!
            float speed = glm::length(p.velocity);
            if (speed > 1.15f)
            {
                for (auto& t : gTargets)
                {
                    // Transform projectile position into target's yaw-local space for accurate rotated hit detection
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

                        // Bounce projectile back realistically
                        p.velocity = -impactDir * (speed * 0.35f) + glm::vec3(0.0f, 1.8f, 0.0f);
                        p.angularVel += glm::vec3(180.0f, -150.0f, 120.0f);

                        // Trigger physical reaction on the monitoapegar target!
                        if (!t.isHit)
                        {
                            t.isHit = true;
                            t.hitFlashTimer = 1.5f;
                            t.fallAxis = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), impactDir));
                            t.fallSpeedDeg = 220.0f + speed * 26.0f;
                            t.velocity = impactDir * std::clamp(speed * 0.42f, 2.2f, 5.2f) + glm::vec3(0.0f, 1.6f, 0.0f);

                            int hits = countKnockedTargets();
                            std::cout << "[IMPACTO!] Derribaste objetivo #" << (t.id + 1)
                                      << " con " << p.name << "! (" << hits << "/" << gTargets.size() << ")" << std::endl;

                            if (hits >= static_cast<int>(gTargets.size()) && !gTargets.empty() && !gVictory)
                            {
                                gVictory = true;
                                gVictoryTime = 0.0f;
                                std::cout << "\n**************************************************" << std::endl;
                                std::cout << "  VICTORIA! Has derribado TODOS los objetivos!" << std::endl;
                                std::cout << "  Presiona [R] para reiniciar la partida." << std::endl;
                                std::cout << "**************************************************\n" << std::endl;
                            }
                        }
                        else
                        {
                            // Even already-hit targets react physically if struck again
                            t.velocity += impactDir * 2.0f + glm::vec3(0.0f, 1.0f, 0.0f);
                            t.hitFlashTimer = 0.7f;
                        }
                    }
                }
            }
        }

        // Rescue check: if projectile falls out of bounds, below floor, or gets stuck in an unreachable spot
        bool outOfBounds = !gSceneCollider.bounds.isInsideXZ(p.position, 0.05f) ||
                           p.position.y < gSceneCollider.bounds.killFloorY;
        bool stuckHigh = (p.position.y > gSceneCollider.bounds.maxReachableY && glm::length(p.velocity) < 0.35f);

        if (outOfBounds)
        {
            rescueProjectile(p, "fuera de limites");
        }
        else if (stuckHigh)
        {
            p.stuckTimer += dt;
            if (p.stuckTimer > 2.2f)
                rescueProjectile(p, "ubicacion inaccesible en altura");
        }
        else
        {
            p.stuckTimer = 0.0f;
        }
    }

    // 6. Simple projectile-vs-projectile separation so objects don't overlap on the floor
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
                    glm::vec3 imp = n * (vn * 0.65f);
                    gProjectiles[i].velocity += imp;
                    gProjectiles[j].velocity -= imp;
                }
            }
        }
    }

    // 7. Update targets physical knockdown & floor/wall collision
    for (auto& t : gTargets)
    {
        if (t.hitFlashTimer > 0.0f)
            t.hitFlashTimer = std::max(0.0f, t.hitFlashTimer - dt);

        if (!t.isHit) continue;

        // Tipping over rotation (falls smoothly onto ground up to ~86 deg with small bounce)
        if (t.fallAngleDeg < 86.0f || std::fabs(t.fallSpeedDeg) > 1.0f)
        {
            t.fallSpeedDeg += 340.0f * dt; // rotational gravity torque
            t.fallAngleDeg += t.fallSpeedDeg * dt;
            if (t.fallAngleDeg >= 86.0f)
            {
                t.fallAngleDeg = 86.0f;
                if (t.fallSpeedDeg > 40.0f)
                    t.fallSpeedDeg = -t.fallSpeedDeg * 0.22f; // small wood bounce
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

    // 8. Highlight aimed pickupable object & update victory timer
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
        // Celebratory warm golden & vibrant festive lighting on Victory!
        float pulse = 0.5f + 0.5f * std::sin(timeSec * 3.5f);
        shader.setVec3("skyAmbient", glm::vec3(0.45f, 0.42f, 0.28f) + glm::vec3(0.15f * pulse, 0.12f * pulse, 0.04f));
        shader.setVec3("groundAmbient", glm::vec3(0.24f, 0.20f, 0.12f));

        shader.setVec3("dirLight.direction", glm::vec3(-0.35f, -0.85f, -0.35f));
        shader.setVec3("dirLight.ambient",   glm::vec3(0.18f, 0.16f, 0.10f));
        shader.setVec3("dirLight.diffuse",   glm::vec3(1.25f, 1.05f, 0.72f));
        shader.setVec3("dirLight.specular",  glm::vec3(1.00f, 0.90f, 0.55f));

        const glm::vec3 colors[4] = {
            { 1.8f, 1.35f, 0.2f }, // gold
            { 0.2f, 1.65f, 0.7f }, // emerald
            { 0.3f, 1.15f, 1.9f }, // sky cyan
            { 1.7f, 0.65f, 0.3f }  // warm amber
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
        // Bright, natural desert daylight + warm courtyard lantern accents
        shader.setVec3("skyAmbient", glm::vec3(0.36f, 0.42f, 0.52f));
        shader.setVec3("groundAmbient", glm::vec3(0.26f, 0.19f, 0.13f));

        shader.setVec3("dirLight.direction", glm::vec3(-0.45f, -0.82f, -0.35f));
        shader.setVec3("dirLight.ambient",   glm::vec3(0.10f, 0.09f, 0.08f));
        shader.setVec3("dirLight.diffuse",   glm::vec3(1.15f, 1.05f, 0.90f));
        shader.setVec3("dirLight.specular",  glm::vec3(0.75f, 0.70f, 0.60f));

        // 2 warm courtyard fill lights so every corner of modeloEcenario looks rich and vivid
        const glm::vec3 lanternPos[4] = {
            { 4.5f, 5.2f, -2.5f },
            { 0.5f, 5.2f, -6.8f },
            { -2.8f, 5.0f, -2.5f },
            { 2.5f, 4.8f,  1.2f }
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

void updateWindowTitle(GLFWwindow* window)
{
    static double lastUpdate = 0.0;
    double now = glfwGetTime();
    if (now - lastUpdate < 0.12) return;
    lastUpdate = now;

    std::ostringstream ss;
    ss << std::fixed << std::setprecision(2);
    if (gVictory)
    {
        ss << "*** VICTORIA! (" << countKnockedTargets() << "/" << gTargets.size()
           << " objetivos derribados) *** Presiona [R] para reiniciar";
    }
    else if (gDebugMode)
    {
        ss << "[MODO DEBUG" << (gDebugFreeFly ? " - FLY" : "") << "] "
           << "Jug:(" << gPlayerFeetPos.x << "," << gPlayerFeetPos.y << "," << gPlayerFeetPos.z << ") "
           << "Aim:(" << gDebugAimPoint.x << "," << gDebugAimPoint.y << "," << gDebugAimPoint.z << ") | "
           << "Slot:[objecto" << (gDebugProjSlot + 1) << "] [P]Obj [T]Monito [U]Jug [G]Guardar [F1/B]Salir";
    }
    else
    {
        ss << "Proyecto 3D | Objetivos: " << countKnockedTargets() << "/" << gTargets.size();
        if (gHeldProjectileIdx != -1)
            ss << " | En mano: " << gProjectiles[gHeldProjectileIdx].name << " ([Click/F] Lanzar [Q] Soltar)";
        else if (gAimedProjectileIdx != -1)
            ss << " | Apuntando: " << gProjectiles[gAimedProjectileIdx].name << " ([E/Click] Tomar)";
        else
            ss << " | [WASD] Mover [E/Click] Tomar/Lanzar [R] Reiniciar [F1/B] Debug";
    }
    glfwSetWindowTitle(window, ss.str().c_str());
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

    GLFWwindow* window = glfwCreateWindow(INIT_WINDOW_W, INIT_WINDOW_H, "Proyecto 3D - Cargando modelos...", nullptr, nullptr);
    if (!window)
    {
        std::cerr << "Error al crear la ventana GLFW" << std::endl;
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(window);
    glfwSwapInterval(1); // VSync

    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress)))
    {
        std::cerr << "Error al inicializar GLAD" << std::endl;
        glfwTerminate();
        return -1;
    }

    glfwSetFramebufferSizeCallback(window, FramebufferSizeCallback);
    glfwSetCursorPosCallback(window, MouseCallback);
    glfwSetScrollCallback(window, ScrollCallback);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_MULTISAMPLE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_CULL_FACE); // Respect double-sided GLB materials cleanly

    // Resolve shader paths robustly from root or build/
    std::string vsPath = Model::resolveFilePath("VertexShader.vs");
    std::string fsPath = Model::resolveFilePath("FragmentShader.fs");
    if (vsPath.empty() || fsPath.empty())
    {
        std::cerr << "ERROR: No se encontraron VertexShader.vs / FragmentShader.fs" << std::endl;
        glfwTerminate();
        return -1;
    }
    Shader shader(vsPath.c_str(), fsPath.c_str());

    // Load 3D GLB scenario with full triangle collision mesh
    std::cout << "[Init] Cargando escenario Modelos/modeloEcenario.glb ..." << std::endl;
    if (!gScenarioModel.load("Modelos/modeloEcenario.glb", ModelPivotMode::None, true))
    {
        std::cerr << "ERROR CRITICO: No se pudo cargar Modelos/modeloEcenario.glb" << std::endl;
        glfwTerminate();
        return -1;
    }
    gSceneCollider.build(gScenarioModel.collisionTriangles, 0.5f);

    // Load target model (monitoapegar.glb) with bottom-centered pivot for clean knockdown tipping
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

    // Preload all throwables & build entities
    rebuildEntitiesFromConfig(true);

    // Procedural helpers (debug aim beacon, victory trophy, crosshair)
    PrimitiveMesh beaconMesh;
    beaconMesh.createOctahedron();

    CrosshairRenderer crosshair;
    crosshair.init();

    printControlsHelp();

    float lastFrame = static_cast<float>(glfwGetTime());

    while (!glfwWindowShouldClose(window))
    {
        float currentFrame = static_cast<float>(glfwGetTime());
        float dt = currentFrame - lastFrame;
        lastFrame = currentFrame;

        processInput(window, dt);
        updateSimulation(dt);
        updateWindowTitle(window);

        // Sky color (transitions to vibrant celebratory sunset gold on Victory!)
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
        glm::mat4 projection = glm::perspective(glm::radians(gCamera.Zoom),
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
                // Celebratory hover, spin, scale pulse & golden shimmer
                float wave = std::sin(gVictoryTime * 4.0f + t.id * 1.1f);
                drawPos.y += 0.28f + 0.10f * wave;
                drawScale *= (1.08f + 0.08f * wave);
                extraSpin = gVictoryTime * 110.0f + t.id * 45.0f;
                tint = glm::vec3(1.15f, 1.05f, 0.65f);
                glow = glm::vec3(0.35f, 0.28f, 0.05f) * (0.65f + 0.35f * wave);
            }
            else if (t.isHit)
            {
                tint = glm::vec3(0.65f, 1.05f, 0.72f); // Clear green-tinted knocked state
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

        // 3. Draw Throwable Projectiles (objecto1..objecto8)
        for (const auto& p : gProjectiles)
        {
            if (!p.model || !p.model->loaded) continue;

            glm::mat4 model(1.0f);
            glm::vec3 drawPos = p.position;
            float drawScale = p.scale;
            glm::vec3 tint(1.0f);
            glm::vec3 glow(0.0f);

            if (p.id == gAimedProjectileIdx && !p.isHeld)
            {
                // Highlight when in pickup range & crosshair is aiming at it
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

        // 4. Victory 3D Visual Celebration Monument (floating golden star beacons over courtyard)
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
            // Live aim marker
            float pulse = 0.5f + 0.5f * std::sin(currentFrame * 6.0f);
            glm::mat4 m(1.0f);
            m = glm::translate(m, gDebugAimPoint + glm::vec3(0.0f, 0.18f + 0.05f * pulse, 0.0f));
            m = glm::rotate(m, currentFrame * 2.5f, glm::vec3(0.0f, 1.0f, 0.0f));
            m = glm::scale(m, glm::vec3(0.10f, 0.16f, 0.10f));
            drawUntexturedPrimitive(shader, beaconMesh, m,
                                    glm::vec4(0.1f, 0.95f, 1.0f, 1.0f),
                                    glm::vec3(0.1f, 0.75f, 0.9f));

            // Pins above target spawns (red/orange) and projectile spawns (green)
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

        // 6. Draw 2D Screen-Space Crosshair
        glm::vec4 crossCol(1.0f, 1.0f, 1.0f, 0.9f);
        float crossPx = 12.0f;
        if (gVictory)
        {
            crossCol = glm::vec4(1.0f, 0.88f, 0.2f, 1.0f);
            crossPx = 16.0f;
        }
        else if (gDebugMode)
        {
            crossCol = glm::vec4(0.15f, 0.95f, 1.0f, 1.0f);
            crossPx = 15.0f;
        }
        else if (gHeldProjectileIdx != -1)
        {
            crossCol = glm::vec4(1.0f, 0.78f, 0.22f, 0.95f);
            crossPx = 14.0f;
        }
        else if (gAimedProjectileIdx != -1)
        {
            crossCol = glm::vec4(0.25f, 1.0f, 0.35f, 1.0f);
            crossPx = 18.0f;
        }
        crosshair.draw(gWindowW, gWindowH, crossPx, crossCol);

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    beaconMesh.destroy();
    crosshair.destroy();
    glfwTerminate();
    return 0;
}
