#ifndef SPAWN_CONFIG_H
#define SPAWN_CONFIG_H

#include <glm/glm.hpp>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include "MiniJson.h"

// Default number of targets (monitoapegar) required to win.
// Easily editable here or directly inside spawns_config.json!
constexpr int DEFAULT_TARGET_COUNT = 5;

struct PlayerSpawnData
{
    glm::vec3 position = glm::vec3(4.50f, 3.02f, 0.80f);
    float yaw = -90.0f;
};

struct ProjectileSpawnData
{
    std::string modelPath;
    std::string name;
    float scale = 0.70f;
    glm::vec3 position = glm::vec3(0.0f);
};

struct TargetSpawnData
{
    glm::vec3 position = glm::vec3(0.0f);
    float yaw = 0.0f;
    float scale = 1.0f;
};

struct SpawnsConfig
{
    int targetCount = DEFAULT_TARGET_COUNT;
    PlayerSpawnData player;
    std::vector<ProjectileSpawnData> projectiles;
    std::vector<TargetSpawnData> targets;

    static SpawnsConfig createDefault()
    {
        SpawnsConfig cfg;
        cfg.targetCount = DEFAULT_TARGET_COUNT;
        cfg.player.position = glm::vec3(4.50f, 3.02f, 0.80f);
        cfg.player.yaw = -90.0f;

        // All 8 throwable models (objecto1..objecto8) placed in verified obstacle-free courtyard spots
        cfg.projectiles = {
            { "Modelos/objecto1.glb", "Volleyball",    0.72f, glm::vec3(4.30f, 3.02f, -0.50f) },
            { "Modelos/objecto2.glb", "Football",      0.70f, glm::vec3(5.00f, 3.02f, -1.20f) },
            { "Modelos/objecto3.glb", "BowlingBall",   0.72f, glm::vec3(4.40f, 3.02f, -2.00f) },
            { "Modelos/objecto4.glb", "TennisRacket",  0.52f, glm::vec3(5.10f, 3.02f, -2.70f) },
            { "Modelos/objecto5.glb", "TennisBall",    1.65f, glm::vec3(4.40f, 3.02f, -3.40f) },
            { "Modelos/objecto6.glb", "BaseballBat",   0.46f, glm::vec3(3.80f, 3.02f,  1.30f) },
            { "Modelos/objecto7.glb", "SoccerBall",    0.72f, glm::vec3(2.80f, 3.02f,  1.40f) },
            { "Modelos/objecto8.glb", "Baseball",      1.60f, glm::vec3(4.40f, 3.02f, -4.30f) }
        };

        // 5 monitoapegar targets in verified obstacle-free courtyard spots
        cfg.targets = {
            { glm::vec3( 4.80f, 3.02f, -5.80f),   0.0f, 1.0f },
            { glm::vec3( 1.50f, 3.02f, -7.20f),   0.0f, 1.0f },
            { glm::vec3(-1.20f, 3.02f, -7.20f),   0.0f, 1.0f },
            { glm::vec3(-3.20f, 3.02f, -6.20f),  45.0f, 1.0f },
            { glm::vec3( 4.50f, 3.02f, -3.00f),   0.0f, 1.0f }
        };

        return cfg;
    }

    static std::string resolveConfigPathForRead()
    {
        // Prefer canonical repo-root spawns_config.json when running from build/ or build/Release/
        const std::vector<std::string> candidates = {
            "../../spawns_config.json",
            "../spawns_config.json",
            "spawns_config.json"
        };
        for (const auto& p : candidates)
        {
            std::ifstream f(p);
            if (f.good()) return p;
        }
        return "";
    }

    static std::string resolveConfigPathForWrite()
    {
        // Prefer existing project-root file when running from build/ or build/Debug/
        if (std::ifstream("../../spawns_config.json").good()) return "../../spawns_config.json";
        if (std::ifstream("../spawns_config.json").good())    return "../spawns_config.json";
        if (std::ifstream("spawns_config.json").good())       return "spawns_config.json";
        return "spawns_config.json";
    }

    bool loadFromFile(const std::string& path)
    {
        std::ifstream f(path);
        if (!f.is_open()) return false;

        std::stringstream ss;
        ss << f.rdbuf();
        JsonValue root;
        if (!MiniJsonParser::parse(ss.str(), root) || !root.isObject())
        {
            std::cerr << "[SpawnConfig] Error parseando JSON: " << path << std::endl;
            return false;
        }

        SpawnsConfig defaults = createDefault();

        targetCount = root.has("targetCount") ? std::max(1, root.get("targetCount").asInt(DEFAULT_TARGET_COUNT)) : DEFAULT_TARGET_COUNT;

        if (root.has("playerSpawn") && root.get("playerSpawn").isObject())
        {
            const auto& ps = root.get("playerSpawn");
            player.position.x = ps.get("x").asFloat(defaults.player.position.x);
            player.position.y = ps.get("y").asFloat(defaults.player.position.y);
            player.position.z = ps.get("z").asFloat(defaults.player.position.z);
            player.yaw        = ps.get("yaw").asFloat(defaults.player.yaw);
        }
        else
        {
            player = defaults.player;
        }

        if (root.has("projectiles") && root.get("projectiles").isArray() && root.get("projectiles").size() > 0)
        {
            projectiles.clear();
            const auto& arr = root.get("projectiles");
            for (size_t i = 0; i < arr.size(); ++i)
            {
                const auto& item = arr.at(i);
                if (!item.isObject()) continue;
                ProjectileSpawnData p;
                p.modelPath  = item.has("model") ? item.get("model").asString() : ("Modelos/objecto" + std::to_string((i % 8) + 1) + ".glb");
                p.name       = item.has("name")  ? item.get("name").asString()  : ("Objeto" + std::to_string(i + 1));
                p.scale      = item.has("scale") ? item.get("scale").asFloat(0.70f) : 0.70f;
                p.position.x = item.get("x").asFloat(0.0f);
                p.position.y = item.get("y").asFloat(3.02f);
                p.position.z = item.get("z").asFloat(0.0f);
                projectiles.push_back(p);
            }
        }
        else
        {
            projectiles = defaults.projectiles;
        }

        if (root.has("targets") && root.get("targets").isArray() && root.get("targets").size() > 0)
        {
            targets.clear();
            const auto& arr = root.get("targets");
            for (size_t i = 0; i < arr.size(); ++i)
            {
                const auto& item = arr.at(i);
                if (!item.isObject()) continue;
                TargetSpawnData t;
                t.position.x = item.get("x").asFloat(0.0f);
                t.position.y = item.get("y").asFloat(3.02f);
                t.position.z = item.get("z").asFloat(0.0f);
                t.yaw        = item.has("yaw")   ? item.get("yaw").asFloat(0.0f)   : 0.0f;
                t.scale      = item.has("scale") ? item.get("scale").asFloat(1.0f) : 1.0f;
                targets.push_back(t);
            }
        }
        else
        {
            targets = defaults.targets;
        }

        std::cout << "[SpawnConfig] Cargado desde: " << path
                  << " | proyectiles=" << projectiles.size()
                  << " | objetivos=" << targets.size()
                  << " (meta=" << targetCount << ")" << std::endl;
        return true;
    }

    bool saveToFile(const std::string& path) const
    {
        std::ofstream f(path);
        if (!f.is_open())
        {
            std::cerr << "[SpawnConfig] Error abriendo para escribir: " << path << std::endl;
            return false;
        }

        f << std::fixed << std::setprecision(3);
        f << "{\n";
        f << "  \"targetCount\": " << targetCount << ",\n";
        f << "  \"playerSpawn\": { \"x\": " << player.position.x
          << ", \"y\": " << player.position.y
          << ", \"z\": " << player.position.z
          << ", \"yaw\": " << player.yaw << " },\n";

        f << "  \"projectiles\": [\n";
        for (size_t i = 0; i < projectiles.size(); ++i)
        {
            const auto& p = projectiles[i];
            f << "    { \"model\": \"" << p.modelPath
              << "\", \"name\": \"" << p.name
              << "\", \"scale\": " << p.scale
              << ", \"x\": " << p.position.x
              << ", \"y\": " << p.position.y
              << ", \"z\": " << p.position.z << " }"
              << (i + 1 < projectiles.size() ? "," : "") << "\n";
        }
        f << "  ],\n";

        f << "  \"targets\": [\n";
        for (size_t i = 0; i < targets.size(); ++i)
        {
            const auto& t = targets[i];
            f << "    { \"x\": " << t.position.x
              << ", \"y\": " << t.position.y
              << ", \"z\": " << t.position.z
              << ", \"yaw\": " << t.yaw
              << ", \"scale\": " << t.scale << " }"
              << (i + 1 < targets.size() ? "," : "") << "\n";
        }
        f << "  ]\n";
        f << "}\n";

        std::cout << "[SpawnConfig] Guardado exitosamente en: " << path << std::endl;
        return true;
    }
};

#endif
