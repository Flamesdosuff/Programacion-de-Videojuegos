#ifndef AUDIO_SYSTEM_H
#define AUDIO_SYSTEM_H

#include "miniaudio.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

class AudioSystem
{
public:
    AudioSystem() = default;
    ~AudioSystem() { shutdown(); }

    AudioSystem(const AudioSystem&) = delete;
    AudioSystem& operator=(const AudioSystem&) = delete;

    bool init()
    {
        if (m_initialized) return true;

        ma_engine_config cfg = ma_engine_config_init();
        cfg.listenerCount = 1;
        ma_result res = ma_engine_init(&cfg, &m_engine);
        if (res != MA_SUCCESS)
        {
            std::cerr << "[Audio] Aviso: no se pudo inicializar dispositivo de audio (codigo " << res << "). Continuando sin audio." << std::endl;
            return false;
        }

        m_initialized = true;
        ma_engine_listener_set_world_up(&m_engine, 0, 0.0f, 1.0f, 0.0f);

        // Pre-resolve audio file paths
        m_pathBgMusic       = resolveAudioPath("audio/musicaDeFondo.mp3");
        m_pathEquip         = resolveAudioPath("audio/equpar.mp3");
        m_pathCharging      = resolveAudioPath("audio/cargando.mp3");
        m_pathFullCharged   = resolveAudioPath("audio/completamentecargado.mp3");
        m_pathThrowNormal   = resolveAudioPath("audio/lanzar.mp3");
        m_pathThrowCharged  = resolveAudioPath("audio/lanzadoCargado.mp3");
        m_pathHitTarget     = resolveAudioPath("audio/golpe.mp3");
        m_pathTargetDeath   = resolveAudioPath("audio/sonidodemuertedetipos.mp3");
        m_pathHitOther      = resolveAudioPath("audio/golpeOtracosa.mp3");
        m_pathVictory       = resolveAudioPath("audio/victortia.mp3");
        m_pathMocking[0]    = resolveAudioPath("audio/moking1.mp3");
        m_pathMocking[1]    = resolveAudioPath("audio/moking2.mp3");
        m_pathMocking[2]    = resolveAudioPath("audio/moking3.mp3");

        initPersistentSound(m_bgMusic, m_bgMusicLoaded, m_pathBgMusic, true, 0.28f);
        initPersistentSound(m_chargingSnd, m_chargingLoaded, m_pathCharging, false, 0.85f);
        initPersistentSound(m_fullChargeSnd, m_fullChargeLoaded, m_pathFullCharged, true, 0.72f);
        initPersistentSound(m_victorySnd, m_victoryLoaded, m_pathVictory, false, 0.85f);

        std::cout << "[Audio] Motor miniaudio 3D inicializado correctamente." << std::endl;
        return true;
    }

    void shutdown()
    {
        if (!m_initialized) return;

        for (auto& v : m_activeVoices)
        {
            ma_sound_stop(&v->sound);
            ma_sound_uninit(&v->sound);
        }
        m_activeVoices.clear();

        if (m_victoryLoaded)    { ma_sound_uninit(&m_victorySnd);    m_victoryLoaded = false; }
        if (m_fullChargeLoaded) { ma_sound_uninit(&m_fullChargeSnd); m_fullChargeLoaded = false; }
        if (m_chargingLoaded)   { ma_sound_uninit(&m_chargingSnd);   m_chargingLoaded = false; }
        if (m_bgMusicLoaded)    { ma_sound_uninit(&m_bgMusic);       m_bgMusicLoaded = false; }

        ma_engine_uninit(&m_engine);
        m_initialized = false;
    }

    void updateListener(const glm::vec3& position, const glm::vec3& forward, const glm::vec3& up)
    {
        if (!m_initialized) return;
        ma_engine_listener_set_position(&m_engine, 0, position.x, position.y, position.z);
        ma_engine_listener_set_direction(&m_engine, 0, forward.x, forward.y, forward.z);
        ma_engine_listener_set_world_up(&m_engine, 0, up.x, up.y, up.z);
        reapFinishedVoices();
    }

    void startBackgroundMusic()
    {
        if (!m_initialized || !m_bgMusicLoaded) return;
        ma_sound_set_looping(&m_bgMusic, MA_TRUE);
        if (!ma_sound_is_playing(&m_bgMusic))
            ma_sound_start(&m_bgMusic);
    }

    void playPickup()
    {
        playOneShot2D(m_pathEquip, 0.85f);
    }

    void startCharging()
    {
        if (!m_initialized) return;
        stopFullChargedLoop();
        if (m_chargingLoaded)
        {
            ma_sound_seek_to_pcm_frame(&m_chargingSnd, 0);
            ma_sound_start(&m_chargingSnd);
        }
    }

    void startFullyChargedLoop()
    {
        if (!m_initialized) return;
        if (m_chargingLoaded)
            ma_sound_stop(&m_chargingSnd);
        if (m_fullChargeLoaded && !ma_sound_is_playing(&m_fullChargeSnd))
        {
            ma_sound_seek_to_pcm_frame(&m_fullChargeSnd, 0);
            ma_sound_set_looping(&m_fullChargeSnd, MA_TRUE);
            ma_sound_start(&m_fullChargeSnd);
        }
    }

    void stopChargeSounds()
    {
        if (!m_initialized) return;
        if (m_chargingLoaded) ma_sound_stop(&m_chargingSnd);
        stopFullChargedLoop();
    }

    void playThrow(bool isCharged)
    {
        stopChargeSounds();
        if (isCharged)
            playOneShot2D(m_pathThrowCharged, 0.95f);
        else
            playOneShot2D(m_pathThrowNormal, 0.90f);
    }

    void playTargetHit3D(const glm::vec3& worldPos, bool playDeathSound)
    {
        playOneShot3D(m_pathHitTarget, worldPos, 1.0f, 1.5f, 20.0f, 1.2f, -1);
        if (playDeathSound)
            playOneShot3D(m_pathTargetDeath, worldPos, 1.0f, 1.8f, 22.0f, 1.15f, -1);
    }

    void playOtherImpact3D(const glm::vec3& worldPos, float volumeScale = 0.85f)
    {
        float vol = std::clamp(volumeScale, 0.18f, 0.95f);
        playOneShot3D(m_pathHitOther, worldPos, vol, 1.0f, 16.0f, 1.4f, -1);
    }

    void playMocking3D(int targetId, int variantIndex, const glm::vec3& worldPos)
    {
        int idx = std::clamp(variantIndex, 0, 2);
        // Avoid stacking multiple taunts from the same target simultaneously
        if (isTargetMocking(targetId)) return;
        playOneShot3D(m_pathMocking[idx], worldPos, 0.95f, 1.4f, 18.0f, 1.35f, targetId);
    }

    void updateTargetMockingPosition(int targetId, const glm::vec3& worldPos)
    {
        if (!m_initialized) return;
        for (auto& v : m_activeVoices)
        {
            if (v->ownerTargetId == targetId)
                ma_sound_set_position(&v->sound, worldPos.x, worldPos.y, worldPos.z);
        }
    }

    void stopTargetMocking(int targetId)
    {
        if (!m_initialized) return;
        for (auto it = m_activeVoices.begin(); it != m_activeVoices.end(); )
        {
            if ((*it)->ownerTargetId == targetId)
            {
                ma_sound_stop(&(*it)->sound);
                ma_sound_uninit(&(*it)->sound);
                it = m_activeVoices.erase(it);
            }
            else
            {
                ++it;
            }
        }
    }

    void playVictory()
    {
        if (!m_initialized || !m_victoryLoaded) return;
        ma_sound_seek_to_pcm_frame(&m_victorySnd, 0);
        ma_sound_start(&m_victorySnd);
    }

    void stopVictory()
    {
        if (!m_initialized || !m_victoryLoaded) return;
        ma_sound_stop(&m_victorySnd);
    }

    void stopAllEffects()
    {
        if (!m_initialized) return;
        stopChargeSounds();
        stopVictory();
        for (auto& v : m_activeVoices)
        {
            ma_sound_stop(&v->sound);
            ma_sound_uninit(&v->sound);
        }
        m_activeVoices.clear();
    }

private:
    struct Voice
    {
        ma_sound sound{};
        int ownerTargetId = -1;
    };

    ma_engine m_engine{};
    bool m_initialized = false;

    ma_sound m_bgMusic{};
    bool m_bgMusicLoaded = false;

    ma_sound m_chargingSnd{};
    bool m_chargingLoaded = false;

    ma_sound m_fullChargeSnd{};
    bool m_fullChargeLoaded = false;

    ma_sound m_victorySnd{};
    bool m_victoryLoaded = false;

    std::vector<std::unique_ptr<Voice>> m_activeVoices;

    std::string m_pathBgMusic;
    std::string m_pathEquip;
    std::string m_pathCharging;
    std::string m_pathFullCharged;
    std::string m_pathThrowNormal;
    std::string m_pathThrowCharged;
    std::string m_pathHitTarget;
    std::string m_pathTargetDeath;
    std::string m_pathHitOther;
    std::string m_pathVictory;
    std::string m_pathMocking[3];

    static std::string resolveAudioPath(const std::string& relPath)
    {
        const std::vector<std::string> prefixes = { "", "./", "../", "../../" };
        for (const auto& pre : prefixes)
        {
            std::string candidate = pre + relPath;
            std::ifstream f(candidate, std::ios::binary);
            if (f.good()) return candidate;
        }
        std::cerr << "[Audio] Aviso: archivo de audio no encontrado: " << relPath << std::endl;
        return "";
    }

    void initPersistentSound(ma_sound& snd, bool& loadedFlag, const std::string& path, bool looping, float volume)
    {
        loadedFlag = false;
        if (path.empty()) return;
        ma_uint32 flags = MA_SOUND_FLAG_NO_SPATIALIZATION | MA_SOUND_FLAG_DECODE;
        if (ma_sound_init_from_file(&m_engine, path.c_str(), flags, nullptr, nullptr, &snd) == MA_SUCCESS)
        {
            ma_sound_set_looping(&snd, looping ? MA_TRUE : MA_FALSE);
            ma_sound_set_volume(&snd, volume);
            loadedFlag = true;
        }
        else
        {
            std::cerr << "[Audio] Error cargando audio persistente: " << path << std::endl;
        }
    }

    void stopFullChargedLoop()
    {
        if (m_fullChargeLoaded)
            ma_sound_stop(&m_fullChargeSnd);
    }

    bool isTargetMocking(int targetId) const
    {
        if (targetId < 0) return false;
        for (const auto& v : m_activeVoices)
        {
            if (v->ownerTargetId == targetId && ma_sound_is_playing(&v->sound))
                return true;
        }
        return false;
    }

    void reapFinishedVoices()
    {
        for (auto it = m_activeVoices.begin(); it != m_activeVoices.end(); )
        {
            if (ma_sound_at_end(&(*it)->sound) || !ma_sound_is_playing(&(*it)->sound))
            {
                ma_sound_uninit(&(*it)->sound);
                it = m_activeVoices.erase(it);
            }
            else
            {
                ++it;
            }
        }
    }

    void playOneShot2D(const std::string& path, float volume)
    {
        if (!m_initialized || path.empty()) return;
        if (m_activeVoices.size() > 32) reapFinishedVoices();

        auto v = std::make_unique<Voice>();
        ma_uint32 flags = MA_SOUND_FLAG_NO_SPATIALIZATION | MA_SOUND_FLAG_DECODE;
        if (ma_sound_init_from_file(&m_engine, path.c_str(), flags, nullptr, nullptr, &v->sound) == MA_SUCCESS)
        {
            ma_sound_set_volume(&v->sound, volume);
            ma_sound_start(&v->sound);
            m_activeVoices.push_back(std::move(v));
        }
    }

    void playOneShot3D(const std::string& path, const glm::vec3& pos, float volume,
                       float minDist, float maxDist, float rolloff, int ownerTargetId)
    {
        if (!m_initialized || path.empty()) return;
        if (m_activeVoices.size() > 32) reapFinishedVoices();

        auto v = std::make_unique<Voice>();
        v->ownerTargetId = ownerTargetId;
        ma_uint32 flags = MA_SOUND_FLAG_DECODE;
        if (ma_sound_init_from_file(&m_engine, path.c_str(), flags, nullptr, nullptr, &v->sound) == MA_SUCCESS)
        {
            ma_sound_set_spatialization_enabled(&v->sound, MA_TRUE);
            ma_sound_set_attenuation_model(&v->sound, ma_attenuation_model_inverse);
            ma_sound_set_min_distance(&v->sound, minDist);
            ma_sound_set_max_distance(&v->sound, maxDist);
            ma_sound_set_rolloff(&v->sound, rolloff);
            ma_sound_set_min_gain(&v->sound, 0.03f);
            ma_sound_set_position(&v->sound, pos.x, pos.y, pos.z);
            ma_sound_set_volume(&v->sound, volume);
            ma_sound_start(&v->sound);
            m_activeVoices.push_back(std::move(v));
        }
    }
};

#endif
