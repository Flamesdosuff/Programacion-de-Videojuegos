#ifndef HUD_2D_H
#define HUD_2D_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include "stb_truetype.h"

class Hud2D
{
public:
    void init()
    {
        const char* vsSrc = R"(
            #version 330 core
            layout (location = 0) in vec2 aPos;
            layout (location = 1) in vec2 aUV;
            out vec2 vUV;
            uniform vec2 uScreenSize;
            void main()
            {
                vec2 ndc = (aPos / uScreenSize) * 2.0 - 1.0;
                ndc.y = -ndc.y;
                gl_Position = vec4(ndc, 0.0, 1.0);
                vUV = aUV;
            }
        )";

        const char* fsSrc = R"(
            #version 330 core
            in vec2 vUV;
            out vec4 FragColor;
            uniform vec4 uColor;
            uniform int uUseTex;
            uniform sampler2D uFontTex;
            void main()
            {
                if (uUseTex != 0)
                {
                    float a = texture(uFontTex, vUV).r;
                    FragColor = vec4(uColor.rgb, uColor.a * a);
                }
                else
                {
                    FragColor = uColor;
                }
            }
        )";

        unsigned int vs = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(vs, 1, &vsSrc, nullptr);
        glCompileShader(vs);

        unsigned int fs = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(fs, 1, &fsSrc, nullptr);
        glCompileShader(fs);

        m_program = glCreateProgram();
        glAttachShader(m_program, vs);
        glAttachShader(m_program, fs);
        glLinkProgram(m_program);
        glDeleteShader(vs);
        glDeleteShader(fs);

        glGenVertexArrays(1, &m_vao);
        glGenBuffers(1, &m_vbo);
        glBindVertexArray(m_vao);
        glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
        glBufferData(GL_ARRAY_BUFFER, 0, nullptr, GL_DYNAMIC_DRAW);

        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
        glBindVertexArray(0);

        loadDefaultSystemFont();
    }

    void begin(int winW, int winH)
    {
        m_winW = std::max(1, winW);
        m_winH = std::max(1, winH);
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glUseProgram(m_program);
        glUniform2f(glGetUniformLocation(m_program, "uScreenSize"),
                    static_cast<float>(m_winW), static_cast<float>(m_winH));
    }

    void end() const
    {
        glEnable(GL_DEPTH_TEST);
    }

    void drawRect(float x, float y, float w, float h, const glm::vec4& color) const
    {
        const float verts[24] = {
            x,     y,     0.0f, 0.0f,
            x + w, y,     1.0f, 0.0f,
            x + w, y + h, 1.0f, 1.0f,
            x,     y,     0.0f, 0.0f,
            x + w, y + h, 1.0f, 1.0f,
            x,     y + h, 0.0f, 1.0f
        };
        glUniform1i(glGetUniformLocation(m_program, "uUseTex"), 0);
        glUniform4f(glGetUniformLocation(m_program, "uColor"), color.r, color.g, color.b, color.a);
        glBindVertexArray(m_vao);
        glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_DYNAMIC_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glBindVertexArray(0);
    }

    void drawCrosshair(float halfLen, float thickness, const glm::vec4& color) const
    {
        float cx = m_winW * 0.5f;
        float cy = m_winH * 0.5f;
        drawRect(cx - halfLen, cy - thickness * 0.5f, halfLen * 2.0f, thickness, color);
        drawRect(cx - thickness * 0.5f, cy - halfLen, thickness, halfLen * 2.0f, color);
    }

    // Draws smooth anti-aliased text using the OS default TrueType font (pixelHeight in screen pixels)
    void drawText(float x, float y, const std::string& text, float pixelHeight, const glm::vec4& color) const
    {
        if (text.empty() || !m_fontLoaded) return;

        float scale = pixelHeight / BAKE_PIXEL_HEIGHT;
        std::vector<float> verts;
        verts.reserve(text.size() * 24);

        float curX = 0.0f;
        float curY = 0.0f;

        for (char c : text)
        {
            int code = static_cast<unsigned char>(c);
            if (code < 32 || code >= 128) continue;

            stbtt_aligned_quad q;
            stbtt_GetBakedQuad(m_cdata, ATLAS_W, ATLAS_H, code - 32, &curX, &curY, &q, 1);

            float x0 = x + q.x0 * scale;
            float y0 = y + (q.y0 + BAKE_PIXEL_HEIGHT * 0.80f) * scale;
            float x1 = x + q.x1 * scale;
            float y1 = y + (q.y1 + BAKE_PIXEL_HEIGHT * 0.80f) * scale;

            const float quad[24] = {
                x0, y0, q.s0, q.t0,
                x1, y0, q.s1, q.t0,
                x1, y1, q.s1, q.t1,
                x0, y0, q.s0, q.t0,
                x1, y1, q.s1, q.t1,
                x0, y1, q.s0, q.t1
            };
            verts.insert(verts.end(), quad, quad + 24);
        }

        if (verts.empty()) return;

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_fontTex);
        glUniform1i(glGetUniformLocation(m_program, "uFontTex"), 0);
        glUniform1i(glGetUniformLocation(m_program, "uUseTex"), 1);
        glUniform4f(glGetUniformLocation(m_program, "uColor"), color.r, color.g, color.b, color.a);

        glBindVertexArray(m_vao);
        glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(verts.size() * sizeof(float)), verts.data(), GL_DYNAMIC_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(verts.size() / 4));
        glBindVertexArray(0);
    }

    void destroy()
    {
        if (m_fontTex) { glDeleteTextures(1, &m_fontTex); m_fontTex = 0; }
        if (m_vbo)     { glDeleteBuffers(1, &m_vbo); m_vbo = 0; }
        if (m_vao)     { glDeleteVertexArrays(1, &m_vao); m_vao = 0; }
        if (m_program) { glDeleteProgram(m_program); m_program = 0; }
        m_fontLoaded = false;
    }

private:
    static constexpr int   ATLAS_W = 512;
    static constexpr int   ATLAS_H = 512;
    static constexpr float BAKE_PIXEL_HEIGHT = 64.0f;

    unsigned int m_program = 0;
    unsigned int m_vao = 0;
    unsigned int m_vbo = 0;
    unsigned int m_fontTex = 0;
    int m_winW = 1280;
    int m_winH = 720;

    stbtt_bakedchar m_cdata[96]{};
    bool m_fontLoaded = false;

    void loadDefaultSystemFont()
    {
        const std::vector<std::string> fontCandidates = {
#ifdef _WIN32
            "C:/Windows/Fonts/segoeui.ttf",
            "C:/Windows/Fonts/arial.ttf",
            "C:/Windows/Fonts/calibri.ttf",
#elif defined(__APPLE__)
            "/System/Library/Fonts/Supplemental/Arial.ttf",
            "/System/Library/Fonts/Helvetica.ttc",
            "/Library/Fonts/Arial.ttf",
#else
            "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
            "/usr/share/fonts/TTF/DejaVuSans.ttf",
#endif
        };

        std::vector<unsigned char> ttfBuffer;
        std::string loadedPath;

        for (const auto& path : fontCandidates)
        {
            std::ifstream f(path, std::ios::binary | std::ios::ate);
            if (!f.is_open()) continue;
            size_t sz = static_cast<size_t>(f.tellg());
            if (sz == 0) continue;
            f.seekg(0, std::ios::beg);
            ttfBuffer.resize(sz);
            if (f.read(reinterpret_cast<char*>(ttfBuffer.data()), sz))
            {
                loadedPath = path;
                break;
            }
        }

        if (ttfBuffer.empty())
        {
            std::cerr << "[HUD] Aviso: no se encontro una fuente del sistema para el texto 2D." << std::endl;
            return;
        }

        std::vector<unsigned char> bitmap(static_cast<size_t>(ATLAS_W) * static_cast<size_t>(ATLAS_H), 0);
        int res = stbtt_BakeFontBitmap(ttfBuffer.data(), 0, BAKE_PIXEL_HEIGHT,
                                       bitmap.data(), ATLAS_W, ATLAS_H, 32, 96, m_cdata);
        if (res <= 0)
        {
            std::cerr << "[HUD] Error rasterizando la fuente: " << loadedPath << std::endl;
            return;
        }

        glGenTextures(1, &m_fontTex);
        glBindTexture(GL_TEXTURE_2D, m_fontTex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, ATLAS_W, ATLAS_H, 0, GL_RED, GL_UNSIGNED_BYTE, bitmap.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        m_fontLoaded = true;
        std::cout << "[HUD] Fuente predeterminada cargada: " << loadedPath << std::endl;
    }
};

#endif
