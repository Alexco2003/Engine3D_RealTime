#ifndef XML_SCENE_LOADER_H
#define XML_SCENE_LOADER_H

#include <glad/glad.h>
#include <glm/glm.hpp>

#include "Camera.h"
#include "Frustum.h"
#include "Mesh.h"
#include "Model.h"
#include "Octree.h"
#include "SceneNode.h"
#include "XmlParser.h"
#include "stb_image.h"

#include <iostream>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

// Light configuration parsed from <Light ... />
struct XmlLightConfig {
    glm::vec3 position = glm::vec3(0.0f, 6.0f, 8.0f);
    glm::vec3 initialPosition = glm::vec3(0.0f, 6.0f, 8.0f);
    glm::vec3 color = glm::vec3(1.0f, 1.0f, 1.0f);
    float ambient = 0.25f;
    float diffuse = 0.85f;
    float specular = 1.0f;
    bool orbit = true;
    float orbitRadius = 8.0f;
    float orbitSpeed = 0.5f;
    glm::vec3 target = glm::vec3(0.0f, 0.5f, 0.0f);
};

// Octree configuration parsed from <Octree ... />
struct XmlOctreeConfig {
    bool enabled = true;
    AABB worldBounds = AABB(glm::vec3(-25.0f, -8.0f, -25.0f), glm::vec3(25.0f, 18.0f, 25.0f));
    int maxDepth = 4;
    size_t maxObjectsPerNode = 4;
};

// Per-node animation parameters parsed from XML (3-axis spin + vertical bobbing)
struct NodeAnim {
    SceneNode* node = nullptr;
    glm::vec3 baseRotation = glm::vec3(0.0f);
    glm::vec3 spinSpeed = glm::vec3(0.0f);
    float basePosY = 0.0f;
    float bobAmplitude = 0.0f;
    float bobSpeed = 0.0f;
};

// Complete runtime scene populated from our custom XML format
struct LoadedXmlScene {
    std::string name = "Untitled XML Scene";
    glm::vec3 clearColor = glm::vec3(0.14f, 0.19f, 0.23f);

    // Camera defaults
    glm::vec3 cameraPos = glm::vec3(0.0f, 4.0f, 12.0f);
    float cameraYaw = -90.0f;
    float cameraPitch = -15.0f;
    float cameraSpeed = 7.5f;
    float cameraFov = 45.0f;

    XmlLightConfig light;
    XmlOctreeConfig octreeConfig;

    std::unique_ptr<SceneNode> root;
    std::vector<NodeAnim> nodeAnims;
    std::vector<SceneNode*> allRenderables;
    Octree octree;

    // Asset caches so multiple XML nodes sharing a model or texture reuse the same GPU buffers
    std::unordered_map<std::string, std::shared_ptr<Model>> modelCache;
    std::unordered_map<std::string, std::shared_ptr<Mesh>> cubeMeshCache;
};

class XmlSceneLoader {
public:
    static std::unique_ptr<LoadedXmlScene> LoadFromFile(const std::string& filepath,
                                                        Shader* unlitShader = nullptr) {
        auto doc = XmlParser::ParseFile(filepath);
        if (!doc || doc->tag != "Scene") {
            std::cout << "ERROR::XML_SCENE::Root element must be <Scene> in " << filepath << std::endl;
            return nullptr;
        }

        auto scene = std::make_unique<LoadedXmlScene>();
        scene->name = doc->GetString("name", "XML Scene");
        scene->clearColor = doc->GetVec3("clearColor", scene->clearColor);

        // 1. Parse <Camera>
        if (const XmlElement* camElem = doc->FindChild("Camera")) {
            scene->cameraPos = camElem->GetVec3("position", scene->cameraPos);
            scene->cameraYaw = camElem->GetFloat("yaw", scene->cameraYaw);
            scene->cameraPitch = camElem->GetFloat("pitch", scene->cameraPitch);
            scene->cameraSpeed = camElem->GetFloat("speed", scene->cameraSpeed);
            scene->cameraFov = camElem->GetFloat("fov", scene->cameraFov);
        }

        // 2. Parse <Light>
        if (const XmlElement* lightElem = doc->FindChild("Light")) {
            scene->light.position = lightElem->GetVec3("position", scene->light.position);
            scene->light.initialPosition = scene->light.position;
            scene->light.color = lightElem->GetVec3("color", scene->light.color);
            scene->light.ambient = lightElem->GetFloat("ambient", scene->light.ambient);
            scene->light.diffuse = lightElem->GetFloat("diffuse", scene->light.diffuse);
            scene->light.specular = lightElem->GetFloat("specular", scene->light.specular);
            scene->light.orbit = lightElem->GetBool("orbit", scene->light.orbit);
            scene->light.orbitRadius = lightElem->GetFloat("orbitRadius", scene->light.orbitRadius);
            scene->light.orbitSpeed = lightElem->GetFloat("orbitSpeed", scene->light.orbitSpeed);
            scene->light.target = lightElem->GetVec3("target", scene->light.target);
        }

        // 3. Parse <Octree>
        if (const XmlElement* octElem = doc->FindChild("Octree")) {
            scene->octreeConfig.enabled = octElem->GetBool("enabled", true);
            glm::vec3 bMin = octElem->GetVec3("boundsMin", scene->octreeConfig.worldBounds.min);
            glm::vec3 bMax = octElem->GetVec3("boundsMax", scene->octreeConfig.worldBounds.max);
            scene->octreeConfig.worldBounds = AABB(bMin, bMax);
            scene->octreeConfig.maxDepth = octElem->GetInt("maxDepth", 4);
            scene->octreeConfig.maxObjectsPerNode = static_cast<size_t>(octElem->GetInt("maxObjectsPerNode", 4));
        }

        // 4. Parse <SceneGraph> recursively
        scene->root = std::make_unique<SceneNode>("SceneRoot");
        if (const XmlElement* graphElem = doc->FindChild("SceneGraph")) {
            for (const auto& childElem : graphElem->children) {
                if (childElem->tag == "Node") {
                    parseNodeRecursive(*childElem, scene->root.get(), *scene, unlitShader);
                }
            }
        }

        // 5. Propagate initial transforms, compute AABBs, and build the Octree
        scene->root->Update();
        scene->root->CollectRenderables(scene->allRenderables);
        scene->octree.Build(
            scene->octreeConfig.worldBounds,
            scene->allRenderables,
            scene->octreeConfig.maxDepth,
            scene->octreeConfig.maxObjectsPerNode
        );

        return scene;
    }

private:
    static void parseNodeRecursive(const XmlElement& elem,
                                   SceneNode* parent,
                                   LoadedXmlScene& scene,
                                   Shader* unlitShader) {
        std::string nodeName = elem.GetString("name", "UnnamedNode");
        SceneNode* node = parent->CreateChild(nodeName);

        // Visibility flag (visible="true" by default)
        node->visible = elem.GetBool("visible", true);

        // Local Transform
        node->localTransform.position = elem.GetVec3("position", glm::vec3(0.0f));
        node->localTransform.rotation = elem.GetVec3("rotation", glm::vec3(0.0f));
        node->localTransform.scale = elem.GetVec3("scale", glm::vec3(1.0f));
        node->initialTransform = node->localTransform;

        // Optional shader choice: shader="lit" (default) | shader="unlit"
        if (elem.GetString("shader", "lit") == "unlit" && unlitShader != nullptr) {
            node->overrideShader = unlitShader;
        }

        // Optional material color override (overrides embedded .x / .mtl colors when specified in XML)
        if (elem.HasAttribute("color")) {
            node->fallbackColor = elem.GetVec3("color", node->fallbackColor);
            node->overrideMaterialColor = true;
        }
        if (elem.HasAttribute("specular")) {
            node->fallbackSpecular = elem.GetVec3("specular", node->fallbackSpecular);
        }
        if (elem.HasAttribute("shininess")) {
            node->fallbackShininess = elem.GetFloat("shininess", node->fallbackShininess);
        }

        // Optional continuous 3-axis spin and/or vertical bobbing animation
        glm::vec3 spin = elem.GetVec3("spinSpeed", glm::vec3(0.0f));
        if (elem.HasAttribute("spinSpeedX")) spin.x = elem.GetFloat("spinSpeedX", spin.x);
        if (elem.HasAttribute("spinSpeedY")) spin.y = elem.GetFloat("spinSpeedY", spin.y);
        if (elem.HasAttribute("spinSpeedZ")) spin.z = elem.GetFloat("spinSpeedZ", spin.z);

        float bobAmp = elem.GetFloat("bobAmplitude", 0.0f);
        float bobSpd = elem.GetFloat("bobSpeed", 2.0f);

        if (glm::length(spin) > 0.0001f || bobAmp != 0.0f) {
            NodeAnim anim;
            anim.node = node;
            anim.baseRotation = node->localTransform.rotation;
            anim.spinSpeed = spin;
            anim.basePosY = node->localTransform.position.y;
            anim.bobAmplitude = bobAmp;
            anim.bobSpeed = bobSpd;
            scene.nodeAnims.push_back(anim);
        }

        // Geometry payload: type="model" | type="cube" | omitted (Group/Pivot)
        std::string type = elem.GetString("type", "group");
        if (type == "model") {
            std::string path = elem.GetString("path", "");
            bool loadTextures = elem.GetBool("loadTextures", true);
            if (!path.empty()) {
                node->modelPath = path;
                std::string cacheKey = path + (loadTextures ? "|tex" : "|notex");
                auto it = scene.modelCache.find(cacheKey);
                if (it == scene.modelCache.end()) {
                    auto loadedModel = std::make_shared<Model>(path, loadTextures);
                    scene.modelCache[cacheKey] = loadedModel;
                    node->model = loadedModel;
                }
                else {
                    node->model = it->second;
                }
                node->ComputeLocalBounds();
            }
        }
        else if (type == "cube") {
            std::string texPath = elem.GetString("texture", "");
            auto it = scene.cubeMeshCache.find(texPath);
            if (it == scene.cubeMeshCache.end()) {
                auto cubeMesh = createCubeMesh(texPath);
                scene.cubeMeshCache[texPath] = cubeMesh;
                node->mesh = cubeMesh;
            }
            else {
                node->mesh = it->second;
            }
            node->ComputeLocalBounds();
        }

        // Recurse into nested <Node> children
        for (const auto& childElem : elem.children) {
            if (childElem->tag == "Node") {
                parseNodeRecursive(*childElem, node, scene, unlitShader);
            }
        }
    }

    static unsigned int loadTexture(const std::string& path) {
        unsigned int textureID = 0;
        glGenTextures(1, &textureID);

        int width, height, nrComponents;
        stbi_set_flip_vertically_on_load(true);
        unsigned char* data = stbi_load(path.c_str(), &width, &height, &nrComponents, 0);
        if (data) {
            GLenum format = GL_RGB;
            if (nrComponents == 1) format = GL_RED;
            else if (nrComponents == 3) format = GL_RGB;
            else if (nrComponents == 4) format = GL_RGBA;

            glBindTexture(GL_TEXTURE_2D, textureID);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0, format, GL_UNSIGNED_BYTE, data);
            glGenerateMipmap(GL_TEXTURE_2D);

            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

            stbi_image_free(data);
        }
        else {
            std::cout << "ERROR::XML_SCENE::Texture failed to load: " << path << std::endl;
            glDeleteTextures(1, &textureID);
            stbi_image_free(data);
            textureID = 0;
        }
        stbi_set_flip_vertically_on_load(false);
        return textureID;
    }

    static std::shared_ptr<Mesh> createCubeMesh(const std::string& texturePath) {
        std::vector<Vertex> cubeVertices = {
            {{-0.5f, -0.5f, -0.5f}, { 0.0f,  0.0f, -1.0f}, {0.0f, 0.0f}},
            {{ 0.5f, -0.5f, -0.5f}, { 0.0f,  0.0f, -1.0f}, {1.0f, 0.0f}},
            {{ 0.5f,  0.5f, -0.5f}, { 0.0f,  0.0f, -1.0f}, {1.0f, 1.0f}},
            {{-0.5f,  0.5f, -0.5f}, { 0.0f,  0.0f, -1.0f}, {0.0f, 1.0f}},

            {{-0.5f, -0.5f,  0.5f}, { 0.0f,  0.0f,  1.0f}, {0.0f, 0.0f}},
            {{ 0.5f, -0.5f,  0.5f}, { 0.0f,  0.0f,  1.0f}, {1.0f, 0.0f}},
            {{ 0.5f,  0.5f,  0.5f}, { 0.0f,  0.0f,  1.0f}, {1.0f, 1.0f}},
            {{-0.5f,  0.5f,  0.5f}, { 0.0f,  0.0f,  1.0f}, {0.0f, 1.0f}},

            {{-0.5f,  0.5f,  0.5f}, {-1.0f,  0.0f,  0.0f}, {1.0f, 1.0f}},
            {{-0.5f,  0.5f, -0.5f}, {-1.0f,  0.0f,  0.0f}, {0.0f, 1.0f}},
            {{-0.5f, -0.5f, -0.5f}, {-1.0f,  0.0f,  0.0f}, {0.0f, 0.0f}},
            {{-0.5f, -0.5f,  0.5f}, {-1.0f,  0.0f,  0.0f}, {1.0f, 0.0f}},

            {{ 0.5f,  0.5f,  0.5f}, { 1.0f,  0.0f,  0.0f}, {0.0f, 1.0f}},
            {{ 0.5f,  0.5f, -0.5f}, { 1.0f,  0.0f,  0.0f}, {1.0f, 1.0f}},
            {{ 0.5f, -0.5f, -0.5f}, { 1.0f,  0.0f,  0.0f}, {1.0f, 0.0f}},
            {{ 0.5f, -0.5f,  0.5f}, { 1.0f,  0.0f,  0.0f}, {0.0f, 0.0f}},

            {{-0.5f, -0.5f, -0.5f}, { 0.0f, -1.0f,  0.0f}, {0.0f, 1.0f}},
            {{ 0.5f, -0.5f, -0.5f}, { 0.0f, -1.0f,  0.0f}, {1.0f, 1.0f}},
            {{ 0.5f, -0.5f,  0.5f}, { 0.0f, -1.0f,  0.0f}, {1.0f, 0.0f}},
            {{-0.5f, -0.5f,  0.5f}, { 0.0f, -1.0f,  0.0f}, {0.0f, 0.0f}},

            {{-0.5f,  0.5f, -0.5f}, { 0.0f,  1.0f,  0.0f}, {0.0f, 1.0f}},
            {{ 0.5f,  0.5f, -0.5f}, { 0.0f,  1.0f,  0.0f}, {1.0f, 1.0f}},
            {{ 0.5f,  0.5f,  0.5f}, { 0.0f,  1.0f,  0.0f}, {1.0f, 0.0f}},
            {{-0.5f,  0.5f,  0.5f}, { 0.0f,  1.0f,  0.0f}, {0.0f, 0.0f}}
        };

        std::vector<unsigned int> cubeIndices = {
             0,  1,  2,  2,  3,  0,
             4,  5,  6,  6,  7,  4,
             8,  9, 10, 10, 11,  8,
            12, 13, 14, 14, 15, 12,
            16, 17, 18, 18, 19, 16,
            20, 21, 22, 22, 23, 20
        };

        std::vector<Texture> textures;
        if (!texturePath.empty()) {
            unsigned int texId = loadTexture(texturePath);
            if (texId != 0) {
                textures.push_back({ texId, "texture_diffuse", texturePath });
            }
        }
        return std::make_shared<Mesh>(cubeVertices, cubeIndices, textures);
    }
};

#endif
