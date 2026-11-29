#ifndef MODEL_H
#define MODEL_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

#include "Mesh.h"
#include "MiniJson.h"
#include "stb_image.h"

#ifdef USE_ASSIMP
#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#endif

enum class ModelPivotMode
{
    None,           // Keep exact world coordinates from GLB (ideal for scenario)
    CenterAll,      // Center bounding box around (0,0,0) (ideal for throwable projectiles)
    BottomCenterXZ  // Center X & Z around 0, align min.y to 0 (ideal for standing targets)
};

struct CollisionTriangle
{
    glm::vec3 v0;
    glm::vec3 v1;
    glm::vec3 v2;
    glm::vec3 normal;
    glm::vec3 aabbMin;
    glm::vec3 aabbMax;
};

class Model
{
public:
    std::vector<Mesh> meshes;
    std::vector<unsigned int> ownedTextures;
    std::vector<CollisionTriangle> collisionTriangles;

    glm::vec3 boundsMin    = glm::vec3(0.0f);
    glm::vec3 boundsMax    = glm::vec3(0.0f);
    glm::vec3 boundsCenter = glm::vec3(0.0f);
    glm::vec3 boundsSize   = glm::vec3(0.0f);
    float     boundingRadius = 0.2f;
    bool      loaded = false;

    Model() = default;

    Model(const std::string& path, ModelPivotMode pivotMode = ModelPivotMode::None, bool buildCollision = false)
    {
        load(path, pivotMode, buildCollision);
    }

    ~Model()
    {
        cleanupTextures();
    }

    Model(const Model&) = delete;
    Model& operator=(const Model&) = delete;

    Model(Model&& other) noexcept
        : meshes(std::move(other.meshes)),
          ownedTextures(std::move(other.ownedTextures)),
          collisionTriangles(std::move(other.collisionTriangles)),
          boundsMin(other.boundsMin),
          boundsMax(other.boundsMax),
          boundsCenter(other.boundsCenter),
          boundsSize(other.boundsSize),
          boundingRadius(other.boundingRadius),
          loaded(other.loaded)
    {
        other.ownedTextures.clear();
        other.loaded = false;
    }

    Model& operator=(Model&& other) noexcept
    {
        if (this != &other)
        {
            cleanupTextures();
            meshes = std::move(other.meshes);
            ownedTextures = std::move(other.ownedTextures);
            collisionTriangles = std::move(other.collisionTriangles);
            boundsMin = other.boundsMin;
            boundsMax = other.boundsMax;
            boundsCenter = other.boundsCenter;
            boundsSize = other.boundsSize;
            boundingRadius = other.boundingRadius;
            loaded = other.loaded;
            other.ownedTextures.clear();
            other.loaded = false;
        }
        return *this;
    }

    bool load(const std::string& path, ModelPivotMode pivotMode = ModelPivotMode::None, bool buildCollision = false)
    {
        cleanupTextures();
        meshes.clear();
        collisionTriangles.clear();
        loaded = false;

        std::string resolvedPath = resolveFilePath(path);
        if (resolvedPath.empty())
        {
            std::cerr << "[Model] ERROR: No se encontro el archivo de modelo: " << path << std::endl;
            return false;
        }

        std::string ext;
        auto dotPos = resolvedPath.find_last_of('.');
        if (dotPos != std::string::npos)
        {
            ext = resolvedPath.substr(dotPos);
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        }

        bool ok = false;
        if (ext == ".glb")
        {
            ok = loadGLB(resolvedPath, pivotMode, buildCollision);
        }
#ifdef USE_ASSIMP
        else
        {
            ok = loadWithAssimp(resolvedPath, pivotMode, buildCollision);
        }
#else
        else
        {
            std::cerr << "[Model] Formato no soportado sin Assimp: " << resolvedPath << std::endl;
        }
#endif

        loaded = ok;
        if (ok)
        {
            std::cout << "[Model] Cargado: " << resolvedPath
                      << " | mallas=" << meshes.size()
                      << " | texturas=" << ownedTextures.size()
                      << " | bounds=[" << boundsMin.x << "," << boundsMin.y << "," << boundsMin.z << "]..["
                      << boundsMax.x << "," << boundsMax.y << "," << boundsMax.z << "]"
                      << " | colTris=" << collisionTriangles.size() << std::endl;
        }
        return ok;
    }

    void Draw(Shader& shader) const
    {
        for (const auto& mesh : meshes)
        {
            mesh.Draw(shader);
        }
    }

    static std::string resolveFilePath(const std::string& path)
    {
        const std::vector<std::string> prefixes = { "", "./", "../", "../../" };
        for (const auto& prefix : prefixes)
        {
            std::string candidate = prefix + path;
            std::ifstream f(candidate, std::ios::binary);
            if (f.good())
                return candidate;
        }
        return "";
    }

private:
    struct RawMeshData
    {
        std::vector<Vertex> vertices;
        std::vector<unsigned int> indices;
        PBRMaterial material;
        std::string name;
    };

    void cleanupTextures()
    {
        for (unsigned int id : ownedTextures)
        {
            if (id != 0)
                glDeleteTextures(1, &id);
        }
        ownedTextures.clear();
    }

    static unsigned int uploadTextureFromMemory(const unsigned char* bytes, int byteLen)
    {
        if (!bytes || byteLen <= 0) return 0;

        // glTF UVs have (0,0) at top-left, matching stbi row-0 top-left with flip=false
        stbi_set_flip_vertically_on_load(false);

        int width = 0, height = 0, channels = 0;
        unsigned char* data = stbi_load_from_memory(bytes, byteLen, &width, &height, &channels, 4);
        if (!data)
        {
            std::cerr << "[Model] Error decodificando textura embebida con stb_image." << std::endl;
            return 0;
        }

        unsigned int texID = 0;
        glGenTextures(1, &texID);
        glBindTexture(GL_TEXTURE_2D, texID);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
        glGenerateMipmap(GL_TEXTURE_2D);

        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

        stbi_image_free(data);
        return texID;
    }

    static unsigned int uploadTextureFromFile(const std::string& filename)
    {
        stbi_set_flip_vertically_on_load(false);
        int width = 0, height = 0, channels = 0;
        unsigned char* data = stbi_load(filename.c_str(), &width, &height, &channels, 4);
        if (!data) return 0;

        unsigned int texID = 0;
        glGenTextures(1, &texID);
        glBindTexture(GL_TEXTURE_2D, texID);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
        glGenerateMipmap(GL_TEXTURE_2D);

        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

        stbi_image_free(data);
        return texID;
    }

    static glm::mat4 computeNodeLocalMatrix(const JsonValue& node)
    {
        if (node.has("matrix") && node.get("matrix").size() == 16)
        {
            glm::mat4 m(1.0f);
            const auto& arr = node.get("matrix");
            for (int c = 0; c < 4; ++c)
                for (int r = 0; r < 4; ++r)
                    m[c][r] = arr.at(c * 4 + r).asFloat();
            return m;
        }

        glm::mat4 T(1.0f);
        if (node.has("translation") && node.get("translation").size() == 3)
        {
            const auto& t = node.get("translation");
            T = glm::translate(T, glm::vec3(t.at(0).asFloat(), t.at(1).asFloat(), t.at(2).asFloat()));
        }

        glm::mat4 R(1.0f);
        if (node.has("rotation") && node.get("rotation").size() == 4)
        {
            const auto& r = node.get("rotation");
            // glTF quaternion is [x, y, z, w], glm::quat constructor is (w, x, y, z)
            glm::quat q(r.at(3).asFloat(), r.at(0).asFloat(), r.at(1).asFloat(), r.at(2).asFloat());
            R = glm::mat4_cast(glm::normalize(q));
        }

        glm::mat4 S(1.0f);
        if (node.has("scale") && node.get("scale").size() == 3)
        {
            const auto& sc = node.get("scale");
            S = glm::scale(S, glm::vec3(sc.at(0).asFloat(), sc.at(1).asFloat(), sc.at(2).asFloat()));
        }

        return T * R * S;
    }

    static size_t componentByteSize(int componentType)
    {
        switch (componentType)
        {
            case 5120: case 5121: return 1; // BYTE / UBYTE
            case 5122: case 5123: return 2; // SHORT / USHORT
            case 5125: case 5126: return 4; // UINT / FLOAT
            default: return 0;
        }
    }

    static size_t typeComponentCount(const std::string& typeStr)
    {
        if (typeStr == "SCALAR") return 1;
        if (typeStr == "VEC2")   return 2;
        if (typeStr == "VEC3")   return 3;
        if (typeStr == "VEC4")   return 4;
        if (typeStr == "MAT4")   return 16;
        return 0;
    }

    static float readComponentAsFloat(const unsigned char* ptr, int componentType, bool normalized)
    {
        switch (componentType)
        {
            case 5126: { float v; std::memcpy(&v, ptr, 4); return v; }
            case 5121: { uint8_t v = *ptr; return normalized ? (v / 255.0f) : static_cast<float>(v); }
            case 5123: { uint16_t v; std::memcpy(&v, ptr, 2); return normalized ? (v / 65535.0f) : static_cast<float>(v); }
            case 5120: { int8_t v = static_cast<int8_t>(*ptr); return normalized ? std::max(v / 127.0f, -1.0f) : static_cast<float>(v); }
            case 5122: { int16_t v; std::memcpy(&v, ptr, 2); return normalized ? std::max(v / 32767.0f, -1.0f) : static_cast<float>(v); }
            case 5125: { uint32_t v; std::memcpy(&v, ptr, 4); return static_cast<float>(v); }
            default: return 0.0f;
        }
    }

    static uint32_t readIndexValue(const unsigned char* ptr, int componentType)
    {
        switch (componentType)
        {
            case 5121: return static_cast<uint32_t>(*ptr);
            case 5123: { uint16_t v; std::memcpy(&v, ptr, 2); return static_cast<uint32_t>(v); }
            case 5125: { uint32_t v; std::memcpy(&v, ptr, 4); return v; }
            default: return 0;
        }
    }

    bool loadGLB(const std::string& filepath, ModelPivotMode pivotMode, bool buildCollision)
    {
        std::ifstream file(filepath, std::ios::binary | std::ios::ate);
        if (!file.is_open())
        {
            std::cerr << "[Model] No se pudo abrir GLB: " << filepath << std::endl;
            return false;
        }

        size_t fileSize = static_cast<size_t>(file.tellg());
        file.seekg(0, std::ios::beg);
        std::vector<unsigned char> data(fileSize);
        if (!file.read(reinterpret_cast<char*>(data.data()), fileSize))
            return false;

        if (fileSize < 20)
        {
            std::cerr << "[Model] Archivo GLB demasiado pequeno: " << filepath << std::endl;
            return false;
        }

        uint32_t magic = 0, version = 0, totalLen = 0;
        std::memcpy(&magic, data.data() + 0, 4);
        std::memcpy(&version, data.data() + 4, 4);
        std::memcpy(&totalLen, data.data() + 8, 4);

        if (magic != 0x46546C67u || version != 2u)
        {
            std::cerr << "[Model] Encabezado GLB invalido en: " << filepath << std::endl;
            return false;
        }

        std::string jsonStr;
        const unsigned char* binPtr = nullptr;
        size_t binSize = 0;

        size_t offset = 12;
        while (offset + 8 <= fileSize)
        {
            uint32_t chunkLen = 0, chunkType = 0;
            std::memcpy(&chunkLen, data.data() + offset, 4);
            std::memcpy(&chunkType, data.data() + offset + 4, 4);
            offset += 8;
            if (offset + chunkLen > fileSize) break;

            if (chunkType == 0x4E4F534Au) // "JSON"
            {
                jsonStr.assign(reinterpret_cast<const char*>(data.data() + offset), chunkLen);
            }
            else if (chunkType == 0x004E4942u) // "BIN\0"
            {
                binPtr = data.data() + offset;
                binSize = chunkLen;
            }
            offset += chunkLen;
        }

        if (jsonStr.empty())
        {
            std::cerr << "[Model] Chunk JSON vacio en: " << filepath << std::endl;
            return false;
        }

        JsonValue gltf;
        if (!MiniJsonParser::parse(jsonStr, gltf))
        {
            std::cerr << "[Model] Error parseando JSON interno del GLB: " << filepath << std::endl;
            return false;
        }

        const JsonValue& bufferViews = gltf.get("bufferViews");
        const JsonValue& accessors   = gltf.get("accessors");
        const JsonValue& images      = gltf.get("images");
        const JsonValue& textures    = gltf.get("textures");
        const JsonValue& materials   = gltf.get("materials");
        const JsonValue& gltfMeshes  = gltf.get("meshes");
        const JsonValue& nodes       = gltf.get("nodes");
        const JsonValue& scenes      = gltf.get("scenes");

        // 1. Load embedded images into OpenGL textures
        std::vector<unsigned int> imageTexIDs(images.size(), 0);
        for (size_t i = 0; i < images.size(); ++i)
        {
            const JsonValue& img = images.at(i);
            if (img.has("bufferView") && binPtr != nullptr)
            {
                int bvIdx = img.get("bufferView").asInt(-1);
                if (bvIdx >= 0 && static_cast<size_t>(bvIdx) < bufferViews.size())
                {
                    const JsonValue& bv = bufferViews.at(bvIdx);
                    size_t bvOff = static_cast<size_t>(bv.get("byteOffset").asInt(0));
                    size_t bvLen = static_cast<size_t>(bv.get("byteLength").asInt(0));
                    if (bvOff + bvLen <= binSize)
                    {
                        unsigned int tid = uploadTextureFromMemory(binPtr + bvOff, static_cast<int>(bvLen));
                        imageTexIDs[i] = tid;
                        if (tid != 0) ownedTextures.push_back(tid);
                    }
                }
            }
        }

        auto getTextureGLId = [&](int texIndex) -> unsigned int {
            if (texIndex < 0 || static_cast<size_t>(texIndex) >= textures.size()) return 0;
            const JsonValue& tex = textures.at(texIndex);
            int srcIdx = tex.get("source").asInt(-1);
            if (srcIdx < 0 || static_cast<size_t>(srcIdx) >= imageTexIDs.size()) return 0;
            return imageTexIDs[srcIdx];
        };

        // 2. Parse materials
        std::vector<PBRMaterial> parsedMaterials(materials.size());
        for (size_t i = 0; i < materials.size(); ++i)
        {
            const JsonValue& jm = materials.at(i);
            PBRMaterial mat;
            mat.doubleSided = jm.has("doubleSided") ? jm.get("doubleSided").asBool(true) : true;
            if (jm.has("alphaMode"))
            {
                std::string am = jm.get("alphaMode").asString();
                mat.alphaBlend = (am == "BLEND" || am == "MASK");
            }
            if (jm.has("emissiveFactor") && jm.get("emissiveFactor").size() == 3)
            {
                const auto& ef = jm.get("emissiveFactor");
                mat.emissiveFactor = glm::vec3(ef.at(0).asFloat(), ef.at(1).asFloat(), ef.at(2).asFloat());
            }
            if (jm.has("emissiveTexture"))
            {
                mat.emissiveTex = getTextureGLId(jm.get("emissiveTexture").get("index").asInt(-1));
            }
            if (jm.has("pbrMetallicRoughness"))
            {
                const JsonValue& pbr = jm.get("pbrMetallicRoughness");
                if (pbr.has("baseColorFactor") && pbr.get("baseColorFactor").size() == 4)
                {
                    const auto& bcf = pbr.get("baseColorFactor");
                    mat.baseColorFactor = glm::vec4(
                        bcf.at(0).asFloat(1.0f),
                        bcf.at(1).asFloat(1.0f),
                        bcf.at(2).asFloat(1.0f),
                        bcf.at(3).asFloat(1.0f)
                    );
                }
                if (pbr.has("baseColorTexture"))
                {
                    mat.baseColorTex = getTextureGLId(pbr.get("baseColorTexture").get("index").asInt(-1));
                }
                if (pbr.has("metallicFactor"))
                    mat.metallicFactor = pbr.get("metallicFactor").asFloat(0.0f);
                if (pbr.has("roughnessFactor"))
                    mat.roughnessFactor = pbr.get("roughnessFactor").asFloat(0.7f);
            }
            parsedMaterials[i] = mat;
        }

        // Helper to read an accessor slice
        auto getAccessorPtr = [&](int accIdx, const unsigned char*& outPtr, size_t& outCount, size_t& outStride, int& outCompType, size_t& outComps, bool& outNorm) -> bool {
            if (!binPtr || accIdx < 0 || static_cast<size_t>(accIdx) >= accessors.size()) return false;
            const JsonValue& acc = accessors.at(accIdx);
            int bvIdx = acc.get("bufferView").asInt(-1);
            if (bvIdx < 0 || static_cast<size_t>(bvIdx) >= bufferViews.size()) return false;
            const JsonValue& bv = bufferViews.at(bvIdx);

            size_t bvOffset = static_cast<size_t>(bv.get("byteOffset").asInt(0));
            size_t accOffset = static_cast<size_t>(acc.get("byteOffset").asInt(0));
            outCount = static_cast<size_t>(acc.get("count").asInt(0));
            outCompType = acc.get("componentType").asInt(0);
            outComps = typeComponentCount(acc.get("type").asString());
            outNorm = acc.get("normalized").asBool(false);

            size_t elemSize = componentByteSize(outCompType) * outComps;
            if (elemSize == 0 || outCount == 0) return false;
            size_t bvStride = static_cast<size_t>(bv.get("byteStride").asInt(0));
            outStride = (bvStride > 0) ? bvStride : elemSize;

            size_t totalOffset = bvOffset + accOffset;
            if (totalOffset + (outCount - 1) * outStride + elemSize > binSize) return false;
            outPtr = binPtr + totalOffset;
            return true;
        };

        std::vector<RawMeshData> rawMeshes;

        // 3. Traverse scene hierarchy and bake world transforms per node
        auto visitNode = [&](auto&& self, int nodeIdx, const glm::mat4& parentMat) -> void {
            if (nodeIdx < 0 || static_cast<size_t>(nodeIdx) >= nodes.size()) return;
            const JsonValue& node = nodes.at(nodeIdx);
            glm::mat4 worldMat = parentMat * computeNodeLocalMatrix(node);
            std::string nodeName = node.has("name") ? node.get("name").asString() : ("node_" + std::to_string(nodeIdx));

            if (node.has("mesh"))
            {
                int meshIdx = node.get("mesh").asInt(-1);
                if (meshIdx >= 0 && static_cast<size_t>(meshIdx) < gltfMeshes.size())
                {
                    const JsonValue& jm = gltfMeshes.at(meshIdx);
                    const JsonValue& prims = jm.get("primitives");
                    glm::mat3 normalMat = glm::mat3(glm::transpose(glm::inverse(worldMat)));
                    bool mirrored = (glm::determinant(glm::mat3(worldMat)) < 0.0f);

                    for (size_t p = 0; p < prims.size(); ++p)
                    {
                        const JsonValue& prim = prims.at(p);
                        int mode = prim.has("mode") ? prim.get("mode").asInt(4) : 4;
                        if (mode != 4) continue; // Only triangles

                        const JsonValue& attrs = prim.get("attributes");
                        if (!attrs.has("POSITION")) continue;

                        const unsigned char* posPtr = nullptr;
                        size_t vCount = 0, posStride = 0, posComps = 0;
                        int posCompType = 0;
                        bool posNorm = false;
                        if (!getAccessorPtr(attrs.get("POSITION").asInt(-1), posPtr, vCount, posStride, posCompType, posComps, posNorm))
                            continue;

                        const unsigned char* normPtr = nullptr;
                        size_t normCount = 0, normStride = 0, normComps = 0;
                        int normCompType = 0;
                        bool normNorm = false;
                        bool hasNormals = attrs.has("NORMAL") &&
                            getAccessorPtr(attrs.get("NORMAL").asInt(-1), normPtr, normCount, normStride, normCompType, normComps, normNorm);

                        const unsigned char* uvPtr = nullptr;
                        size_t uvCount = 0, uvStride = 0, uvComps = 0;
                        int uvCompType = 0;
                        bool uvNorm = false;
                        bool hasUVs = attrs.has("TEXCOORD_0") &&
                            getAccessorPtr(attrs.get("TEXCOORD_0").asInt(-1), uvPtr, uvCount, uvStride, uvCompType, uvComps, uvNorm);

                        const unsigned char* colPtr = nullptr;
                        size_t colCount = 0, colStride = 0, colComps = 0;
                        int colCompType = 0;
                        bool colNorm = false;
                        bool hasColors = attrs.has("COLOR_0") &&
                            getAccessorPtr(attrs.get("COLOR_0").asInt(-1), colPtr, colCount, colStride, colCompType, colComps, colNorm);

                        RawMeshData rmd;
                        rmd.name = nodeName;
                        rmd.vertices.resize(vCount);

                        size_t posElemCompSize = componentByteSize(posCompType);
                        size_t normElemCompSize = hasNormals ? componentByteSize(normCompType) : 0;
                        size_t uvElemCompSize = hasUVs ? componentByteSize(uvCompType) : 0;
                        size_t colElemCompSize = hasColors ? componentByteSize(colCompType) : 0;

                        for (size_t vi = 0; vi < vCount; ++vi)
                        {
                            Vertex v;
                            const unsigned char* vp = posPtr + vi * posStride;
                            glm::vec3 localPos(
                                readComponentAsFloat(vp + 0 * posElemCompSize, posCompType, posNorm),
                                readComponentAsFloat(vp + 1 * posElemCompSize, posCompType, posNorm),
                                readComponentAsFloat(vp + 2 * posElemCompSize, posCompType, posNorm)
                            );
                            v.Position = glm::vec3(worldMat * glm::vec4(localPos, 1.0f));

                            if (hasNormals && vi < normCount)
                            {
                                const unsigned char* np = normPtr + vi * normStride;
                                glm::vec3 ln(
                                    readComponentAsFloat(np + 0 * normElemCompSize, normCompType, normNorm),
                                    readComponentAsFloat(np + 1 * normElemCompSize, normCompType, normNorm),
                                    readComponentAsFloat(np + 2 * normElemCompSize, normCompType, normNorm)
                                );
                                glm::vec3 wn = normalMat * ln;
                                float len = glm::length(wn);
                                v.Normal = (len > 1e-6f) ? (wn / len) : glm::vec3(0.0f, 1.0f, 0.0f);
                            }

                            if (hasUVs && vi < uvCount)
                            {
                                const unsigned char* up = uvPtr + vi * uvStride;
                                v.TexCoords = glm::vec2(
                                    readComponentAsFloat(up + 0 * uvElemCompSize, uvCompType, uvNorm),
                                    readComponentAsFloat(up + 1 * uvElemCompSize, uvCompType, uvNorm)
                                );
                            }

                            if (hasColors && vi < colCount)
                            {
                                const unsigned char* cp = colPtr + vi * colStride;
                                float r = readComponentAsFloat(cp + 0 * colElemCompSize, colCompType, colNorm);
                                float g = readComponentAsFloat(cp + 1 * colElemCompSize, colCompType, colNorm);
                                float b = readComponentAsFloat(cp + 2 * colElemCompSize, colCompType, colNorm);
                                float a = (colComps >= 4) ? readComponentAsFloat(cp + 3 * colElemCompSize, colCompType, colNorm) : 1.0f;
                                v.Color = glm::vec4(r, g, b, a);
                            }

                            rmd.vertices[vi] = v;
                        }

                        // Indices
                        if (prim.has("indices"))
                        {
                            const unsigned char* idxPtr = nullptr;
                            size_t idxCount = 0, idxStride = 0, idxComps = 0;
                            int idxCompType = 0;
                            bool idxNorm = false;
                            if (getAccessorPtr(prim.get("indices").asInt(-1), idxPtr, idxCount, idxStride, idxCompType, idxComps, idxNorm))
                            {
                                rmd.indices.resize(idxCount);
                                for (size_t ii = 0; ii < idxCount; ++ii)
                                {
                                    rmd.indices[ii] = readIndexValue(idxPtr + ii * idxStride, idxCompType);
                                }
                            }
                        }
                        else
                        {
                            rmd.indices.resize(vCount);
                            for (size_t ii = 0; ii < vCount; ++ii)
                                rmd.indices[ii] = static_cast<unsigned int>(ii);
                        }

                        if (mirrored)
                        {
                            for (size_t ii = 0; ii + 2 < rmd.indices.size(); ii += 3)
                                std::swap(rmd.indices[ii + 1], rmd.indices[ii + 2]);
                        }

                        // Auto-generate normals if missing
                        if (!hasNormals)
                        {
                            for (auto& v : rmd.vertices) v.Normal = glm::vec3(0.0f);
                            for (size_t ii = 0; ii + 2 < rmd.indices.size(); ii += 3)
                            {
                                unsigned int i0 = rmd.indices[ii];
                                unsigned int i1 = rmd.indices[ii + 1];
                                unsigned int i2 = rmd.indices[ii + 2];
                                if (i0 < vCount && i1 < vCount && i2 < vCount)
                                {
                                    glm::vec3 e1 = rmd.vertices[i1].Position - rmd.vertices[i0].Position;
                                    glm::vec3 e2 = rmd.vertices[i2].Position - rmd.vertices[i0].Position;
                                    glm::vec3 fn = glm::cross(e1, e2);
                                    rmd.vertices[i0].Normal += fn;
                                    rmd.vertices[i1].Normal += fn;
                                    rmd.vertices[i2].Normal += fn;
                                }
                            }
                            for (auto& v : rmd.vertices)
                            {
                                float len = glm::length(v.Normal);
                                v.Normal = (len > 1e-6f) ? (v.Normal / len) : glm::vec3(0.0f, 1.0f, 0.0f);
                            }
                        }

                        int matIdx = prim.has("material") ? prim.get("material").asInt(-1) : -1;
                        if (matIdx >= 0 && static_cast<size_t>(matIdx) < parsedMaterials.size())
                            rmd.material = parsedMaterials[matIdx];

                        if (!rmd.vertices.empty() && !rmd.indices.empty())
                            rawMeshes.push_back(std::move(rmd));
                    }
                }
            }

            if (node.has("children"))
            {
                const JsonValue& children = node.get("children");
                for (size_t ci = 0; ci < children.size(); ++ci)
                    self(self, children.at(ci).asInt(-1), worldMat);
            }
        };

        int defaultScene = gltf.has("scene") ? gltf.get("scene").asInt(0) : 0;
        if (defaultScene >= 0 && static_cast<size_t>(defaultScene) < scenes.size())
        {
            const JsonValue& rootNodes = scenes.at(defaultScene).get("nodes");
            for (size_t ri = 0; ri < rootNodes.size(); ++ri)
                visitNode(visitNode, rootNodes.at(ri).asInt(-1), glm::mat4(1.0f));
        }
        else
        {
            for (size_t ni = 0; ni < nodes.size(); ++ni)
                visitNode(visitNode, static_cast<int>(ni), glm::mat4(1.0f));
        }

        if (rawMeshes.empty())
        {
            std::cerr << "[Model] No se encontraron mallas triangulares en: " << filepath << std::endl;
            return false;
        }

        finalizeRawMeshes(rawMeshes, pivotMode, buildCollision);
        return true;
    }

    void finalizeRawMeshes(std::vector<RawMeshData>& rawMeshes, ModelPivotMode pivotMode, bool buildCollision)
    {
        glm::vec3 mn(std::numeric_limits<float>::max());
        glm::vec3 mx(std::numeric_limits<float>::lowest());

        for (const auto& rm : rawMeshes)
        {
            for (const auto& v : rm.vertices)
            {
                mn = glm::min(mn, v.Position);
                mx = glm::max(mx, v.Position);
            }
        }

        glm::vec3 pivotShift(0.0f);
        if (pivotMode == ModelPivotMode::CenterAll)
        {
            pivotShift = -(mn + mx) * 0.5f;
        }
        else if (pivotMode == ModelPivotMode::BottomCenterXZ)
        {
            pivotShift = glm::vec3(-(mn.x + mx.x) * 0.5f, -mn.y, -(mn.z + mx.z) * 0.5f);
        }

        if (glm::length(pivotShift) > 1e-6f)
        {
            for (auto& rm : rawMeshes)
                for (auto& v : rm.vertices)
                    v.Position += pivotShift;
            mn += pivotShift;
            mx += pivotShift;
        }

        boundsMin    = mn;
        boundsMax    = mx;
        boundsCenter = (mn + mx) * 0.5f;
        boundsSize   = mx - mn;
        boundingRadius = 0.5f * glm::length(boundsSize);

        meshes.reserve(rawMeshes.size());
        for (auto& rm : rawMeshes)
        {
            if (buildCollision)
            {
                for (size_t i = 0; i + 2 < rm.indices.size(); i += 3)
                {
                    unsigned int i0 = rm.indices[i];
                    unsigned int i1 = rm.indices[i + 1];
                    unsigned int i2 = rm.indices[i + 2];
                    if (i0 >= rm.vertices.size() || i1 >= rm.vertices.size() || i2 >= rm.vertices.size())
                        continue;

                    glm::vec3 p0 = rm.vertices[i0].Position;
                    glm::vec3 p1 = rm.vertices[i1].Position;
                    glm::vec3 p2 = rm.vertices[i2].Position;
                    glm::vec3 cr = glm::cross(p1 - p0, p2 - p0);
                    float area2 = glm::length(cr);
                    if (area2 < 1e-6f) continue;

                    CollisionTriangle tri;
                    tri.v0 = p0;
                    tri.v1 = p1;
                    tri.v2 = p2;
                    tri.normal = cr / area2;
                    tri.aabbMin = glm::min(p0, glm::min(p1, p2));
                    tri.aabbMax = glm::max(p0, glm::max(p1, p2));
                    collisionTriangles.push_back(tri);
                }
            }

            meshes.emplace_back(std::move(rm.vertices), std::move(rm.indices), rm.material, rm.name);
        }
    }

#ifdef USE_ASSIMP
    static glm::mat4 aiToGlm(const aiMatrix4x4& m)
    {
        glm::mat4 res;
        res[0][0] = m.a1; res[1][0] = m.a2; res[2][0] = m.a3; res[3][0] = m.a4;
        res[0][1] = m.b1; res[1][1] = m.b2; res[2][1] = m.b3; res[3][1] = m.b4;
        res[0][2] = m.c1; res[1][2] = m.c2; res[2][2] = m.c3; res[3][2] = m.c4;
        res[0][3] = m.d1; res[1][3] = m.d2; res[2][3] = m.d3; res[3][3] = m.d4;
        return res;
    }

    bool loadWithAssimp(const std::string& filepath, ModelPivotMode pivotMode, bool buildCollision)
    {
        Assimp::Importer importer;
        const aiScene* scene = importer.ReadFile(
            filepath,
            aiProcess_Triangulate | aiProcess_GenSmoothNormals | aiProcess_JoinIdenticalVertices
        );
        if (!scene || (scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE) || !scene->mRootNode)
        {
            std::cerr << "[Model/Assimp] ERROR: " << importer.GetErrorString() << std::endl;
            return false;
        }

        std::string directory;
        auto slash = filepath.find_last_of("/\\");
        if (slash != std::string::npos) directory = filepath.substr(0, slash);

        std::vector<RawMeshData> rawMeshes;
        auto visit = [&](auto&& self, aiNode* node, const glm::mat4& parentMat) -> void {
            glm::mat4 worldMat = parentMat * aiToGlm(node->mTransformation);
            glm::mat3 normalMat = glm::mat3(glm::transpose(glm::inverse(worldMat)));

            for (unsigned int m = 0; m < node->mNumMeshes; ++m)
            {
                aiMesh* mesh = scene->mMeshes[node->mMeshes[m]];
                RawMeshData rmd;
                rmd.name = node->mName.C_Str();
                rmd.vertices.resize(mesh->mNumVertices);

                for (unsigned int i = 0; i < mesh->mNumVertices; ++i)
                {
                    Vertex v;
                    v.Position = glm::vec3(worldMat * glm::vec4(mesh->mVertices[i].x, mesh->mVertices[i].y, mesh->mVertices[i].z, 1.0f));
                    if (mesh->HasNormals())
                    {
                        glm::vec3 wn = normalMat * glm::vec3(mesh->mNormals[i].x, mesh->mNormals[i].y, mesh->mNormals[i].z);
                        v.Normal = (glm::length(wn) > 1e-6f) ? glm::normalize(wn) : glm::vec3(0.0f, 1.0f, 0.0f);
                    }
                    if (mesh->mTextureCoords[0])
                    {
                        v.TexCoords = glm::vec2(mesh->mTextureCoords[0][i].x, mesh->mTextureCoords[0][i].y);
                    }
                    rmd.vertices[i] = v;
                }

                for (unsigned int f = 0; f < mesh->mNumFaces; ++f)
                {
                    const aiFace& face = mesh->mFaces[f];
                    for (unsigned int j = 0; j < face.mNumIndices; ++j)
                        rmd.indices.push_back(face.mIndices[j]);
                }

                if (mesh->mMaterialIndex < scene->mNumMaterials)
                {
                    aiMaterial* am = scene->mMaterials[mesh->mMaterialIndex];
                    aiColor4D diff(1.0f, 1.0f, 1.0f, 1.0f);
                    if (AI_SUCCESS == aiGetMaterialColor(am, AI_MATKEY_BASE_COLOR, &diff) ||
                        AI_SUCCESS == aiGetMaterialColor(am, AI_MATKEY_COLOR_DIFFUSE, &diff))
                    {
                        rmd.material.baseColorFactor = glm::vec4(diff.r, diff.g, diff.b, diff.a);
                    }

                    aiString texPath;
                    if (am->GetTexture(aiTextureType_BASE_COLOR, 0, &texPath) == AI_SUCCESS ||
                        am->GetTexture(aiTextureType_DIFFUSE, 0, &texPath) == AI_SUCCESS)
                    {
                        const aiTexture* embedded = scene->GetEmbeddedTexture(texPath.C_Str());
                        unsigned int tid = 0;
                        if (embedded && embedded->mHeight == 0)
                        {
                            tid = uploadTextureFromMemory(reinterpret_cast<const unsigned char*>(embedded->pcData), static_cast<int>(embedded->mWidth));
                        }
                        else if (!directory.empty())
                        {
                            tid = uploadTextureFromFile(directory + "/" + texPath.C_Str());
                        }
                        if (tid != 0)
                        {
                            rmd.material.baseColorTex = tid;
                            ownedTextures.push_back(tid);
                        }
                    }
                }

                if (!rmd.vertices.empty() && !rmd.indices.empty())
                    rawMeshes.push_back(std::move(rmd));
            }

            for (unsigned int c = 0; c < node->mNumChildren; ++c)
                self(self, node->mChildren[c], worldMat);
        };

        visit(visit, scene->mRootNode, glm::mat4(1.0f));
        if (rawMeshes.empty()) return false;
        finalizeRawMeshes(rawMeshes, pivotMode, buildCollision);
        return true;
    }
#endif
};

#endif
