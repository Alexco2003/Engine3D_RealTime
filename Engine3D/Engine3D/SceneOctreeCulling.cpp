#include "SceneManager.h"
#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "Camera.h"
#include "Shader.h"
#include "Mesh.h"
#include "Model.h"
#include "SceneNode.h"
#include "Frustum.h"
#include "Octree.h"
#include "LightVisualizer.h"
#include "stb_image.h"

// Window dimensions
static const unsigned int SCR_WIDTH = 1000;
static const unsigned int SCR_HEIGHT = 700;

// Start camera elevated so we see a large part of the Octree world
static Camera camera(glm::vec3(0.0f, 6.0f, 24.0f), glm::vec3(0.0f, 1.0f, 0.0f), -90.0f, -12.0f);

static float lastX = SCR_WIDTH / 2.0f;
static float lastY = SCR_HEIGHT / 2.0f;
static bool firstMouse = true;

static float deltaTime = 0.0f;
static float lastFrame = 0.0f;

// Interactive toggles for demonstrating Octree Frustum Culling
static bool cullingEnabled = true;
static bool showOctreeWireframe = true;
static bool freezeFrustum = false;

static bool cWasPressed = false;
static bool oWasPressed = false;
static bool fWasPressed = false;

static void framebuffer_size_callback(GLFWwindow* window, int width, int height);
static void mouse_callback(GLFWwindow* window, double xpos, double ypos);
static void scroll_callback(GLFWwindow* window, double xoffset, double yoffset);
static void processInput(GLFWwindow* window);

// Helper to load a 2D texture
static unsigned int loadOctreeTexture2D(const char* path) {
    unsigned int textureID;
    glGenTextures(1, &textureID);

    int width, height, nrComponents;
    stbi_set_flip_vertically_on_load(true);
    unsigned char* data = stbi_load(path, &width, &height, &nrComponents, 0);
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
        std::cout << "Texture failed to load at path: " << path << std::endl;
        stbi_image_free(data);
    }
    stbi_set_flip_vertically_on_load(false);
    return textureID;
}

// Helper to create a shared textured unit cube Mesh
static std::shared_ptr<Mesh> createOctreeWoodCubeMesh(const char* texturePath) {
    std::vector<Vertex> cubeVertices = {
        // Back face
        {{-0.5f, -0.5f, -0.5f}, { 0.0f,  0.0f, -1.0f}, {0.0f, 0.0f}},
        {{ 0.5f, -0.5f, -0.5f}, { 0.0f,  0.0f, -1.0f}, {1.0f, 0.0f}},
        {{ 0.5f,  0.5f, -0.5f}, { 0.0f,  0.0f, -1.0f}, {1.0f, 1.0f}},
        {{-0.5f,  0.5f, -0.5f}, { 0.0f,  0.0f, -1.0f}, {0.0f, 1.0f}},
        // Front face
        {{-0.5f, -0.5f,  0.5f}, { 0.0f,  0.0f,  1.0f}, {0.0f, 0.0f}},
        {{ 0.5f, -0.5f,  0.5f}, { 0.0f,  0.0f,  1.0f}, {1.0f, 0.0f}},
        {{ 0.5f,  0.5f,  0.5f}, { 0.0f,  0.0f,  1.0f}, {1.0f, 1.0f}},
        {{-0.5f,  0.5f,  0.5f}, { 0.0f,  0.0f,  1.0f}, {0.0f, 1.0f}},
        // Left face
        {{-0.5f,  0.5f,  0.5f}, {-1.0f,  0.0f,  0.0f}, {1.0f, 1.0f}},
        {{-0.5f,  0.5f, -0.5f}, {-1.0f,  0.0f,  0.0f}, {0.0f, 1.0f}},
        {{-0.5f, -0.5f, -0.5f}, {-1.0f,  0.0f,  0.0f}, {0.0f, 0.0f}},
        {{-0.5f, -0.5f,  0.5f}, {-1.0f,  0.0f,  0.0f}, {1.0f, 0.0f}},
        // Right face
        {{ 0.5f,  0.5f,  0.5f}, { 1.0f,  0.0f,  0.0f}, {0.0f, 1.0f}},
        {{ 0.5f,  0.5f, -0.5f}, { 1.0f,  0.0f,  0.0f}, {1.0f, 1.0f}},
        {{ 0.5f, -0.5f, -0.5f}, { 1.0f,  0.0f,  0.0f}, {1.0f, 0.0f}},
        {{ 0.5f, -0.5f,  0.5f}, { 1.0f,  0.0f,  0.0f}, {0.0f, 0.0f}},
        // Bottom face
        {{-0.5f, -0.5f, -0.5f}, { 0.0f, -1.0f,  0.0f}, {0.0f, 1.0f}},
        {{ 0.5f, -0.5f, -0.5f}, { 0.0f, -1.0f,  0.0f}, {1.0f, 1.0f}},
        {{ 0.5f, -0.5f,  0.5f}, { 0.0f, -1.0f,  0.0f}, {1.0f, 0.0f}},
        {{-0.5f, -0.5f,  0.5f}, { 0.0f, -1.0f,  0.0f}, {0.0f, 0.0f}},
        // Top face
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

    Texture tex;
    tex.id = loadOctreeTexture2D(texturePath);
    tex.type = "texture_diffuse";
    tex.path = texturePath;

    return std::make_shared<Mesh>(cubeVertices, cubeIndices, std::vector<Texture>{ tex });
}

int RunSceneOctreeCulling() {
    // 1. Initialize GLFW (OpenGL 3.3 Core Profile)
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    // 2. Create Window
    GLFWwindow* window = glfwCreateWindow(SCR_WIDTH, SCR_HEIGHT, "Engine 3D - Octree Frustum Culling [C=Cull | O=Octree | F=Freeze]", NULL, NULL);
    if (window == NULL) {
        std::cout << "Error creating GLFW window" << std::endl;
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(g_VSyncEnabled ? 1 : 0);

    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);
    glfwSetCursorPosCallback(window, mouse_callback);
    glfwSetScrollCallback(window, scroll_callback);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

    // 3. Load GLAD
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::cout << "Error loading GLAD" << std::endl;
        return -1;
    }

    glEnable(GL_DEPTH_TEST);

    // Faster flight speed for exploring the large Octree world
    camera.MovementSpeed = 10.0f;

    Shader litShader("shaders/blinn_phong.vert", "shaders/blinn_phong.frag");
    LightVisualizer lightVisualizer;
    WireframeBoxRenderer wireframeRenderer;

    // Load shared GPU assets once (reused across all 64 scene nodes!)
    auto woodCubeMesh = createOctreeWoodCubeMesh("textures/wood.jpg");
    auto pyramidModel = std::make_shared<Model>("models/pyramid.obj", false);
    auto venenoModel = std::make_shared<Model>("models/venevo/venevo.obj");
    auto koenigseggModel = std::make_shared<Model>("models/koenigsegg/koenigsegg.obj");

    // Precompute local AABBs once for shared assets
    AABB cubeLocalAABB = AABB::FromMesh(*woodCubeMesh);
    AABB pyramidLocalAABB = AABB::FromModel(*pyramidModel);
    AABB venenoLocalAABB = AABB::FromModel(*venenoModel);
    AABB koenigseggLocalAABB = AABB::FromModel(*koenigseggModel);

    // POPULATE A 3D WORLD WITH 64 OBJECTS ACROSS ALL 8 OCTANTS
    SceneNode sceneRoot("OctreeWorldRoot");

    // 1. 4x4 grid on 2 vertical layers = 32 textured wood cubes + 28 lit orange pyramids (60 objects)
    int objId = 0;
    const float coords[4] = { -18.0f, -6.0f, 6.0f, 18.0f };
    const float heights[2] = { -3.0f, 6.5f };

    for (int yIdx = 0; yIdx < 2; ++yIdx) {
        for (int xIdx = 0; xIdx < 4; ++xIdx) {
            for (int zIdx = 0; zIdx < 4; ++zIdx) {
                // Reserve the 4 corner ground spots for the 4 cars
                if (yIdx == 0 && (xIdx == 0 || xIdx == 3) && (zIdx == 0 || zIdx == 3))
                    continue;

                bool isCube = ((xIdx + zIdx + yIdx) % 2 == 0);
                SceneNode* node = sceneRoot.CreateChild((isCube ? "Cube_" : "Pyramid_") + std::to_string(objId++));
                node->localTransform.position = glm::vec3(coords[xIdx], heights[yIdx], coords[zIdx]);
                node->localTransform.rotation = glm::vec3(0.0f, (xIdx * 25.0f + zIdx * 40.0f), 0.0f);

                if (isCube) {
                    node->mesh = woodCubeMesh;
                    node->localBounds = cubeLocalAABB;
                    node->hasBounds = true;
                    node->localTransform.scale = glm::vec3(1.6f);
                }
                else {
                    node->model = pyramidModel;
                    node->modelPath = "models/pyramid.obj";
                    node->localBounds = pyramidLocalAABB;
                    node->hasBounds = true;
                    node->fallbackColor = glm::vec3(1.0f, 0.55f, 0.15f);
                    node->fallbackSpecular = glm::vec3(1.0f, 0.85f, 0.6f);
                    node->fallbackShininess = 64.0f;
                    node->localTransform.scale = glm::vec3(1.1f);
                }
            }
        }
    }

    // 2. Add 4 detailed cars in the 4 outer corners of the lower layer (total = 64 objects)
    struct CarPlacement { const char* name; glm::vec3 pos; float yaw; bool isVeneno; };
    CarPlacement cars[4] = {
        { "Veneno_NW",     {-18.0f, -3.0f, -18.0f},  45.0f, true  },
        { "Koenigsegg_NE", { 18.0f, -3.0f, -18.0f}, -45.0f, false },
        { "Koenigsegg_SW", {-18.0f, -3.0f,  18.0f}, 135.0f, false },
        { "Veneno_SE",     { 18.0f, -3.0f,  18.0f}, -135.0f, true }
    };

    for (const auto& c : cars) {
        SceneNode* carNode = sceneRoot.CreateChild(c.name);
        carNode->localTransform.position = c.pos;
        carNode->localTransform.rotation = glm::vec3(0.0f, c.yaw, 0.0f);
        carNode->localTransform.scale = glm::vec3(0.1f);
        if (c.isVeneno) {
            carNode->model = venenoModel;
            carNode->modelPath = "models/venevo/venevo.obj";
            carNode->localBounds = venenoLocalAABB;
        }
        else {
            carNode->model = koenigseggModel;
            carNode->modelPath = "models/koenigsegg/koenigsegg.obj";
            carNode->localBounds = koenigseggLocalAABB;
        }
        carNode->hasBounds = true;
    }

    // Propagate world matrices & world AABBs for all 64 objects
    sceneRoot.Update();

    // Collect all renderable nodes and build the spatial Octree
    std::vector<SceneNode*> allRenderables;
    sceneRoot.CollectRenderables(allRenderables);

    AABB worldBounds(glm::vec3(-26.0f, -8.0f, -26.0f), glm::vec3(26.0f, 14.0f, 26.0f));
    Octree octree;
    octree.Build(worldBounds, allRenderables, 4, 4);

    std::cout << "\n=== OCTREE FRUSTUM CULLING DEMO ===\n";
    std::cout << "Total objects: " << allRenderables.size()
              << " | Octree nodes built: " << octree.totalNodeCount << "\n";
    std::cout << "Controls: WASDQE = Fly | Mouse = Look | Scroll = Zoom | ESC = Exit\n";
    std::cout << "Toggles:  C = Culling ON/OFF | O = Octree Wireframe ON/OFF | F = Freeze/Unfreeze Frustum\n\n";

    Frustum activeFrustum;
    std::vector<SceneNode*> visibleNodes;
    std::vector<AABB> visibleOctreeBoxes;
    std::vector<AABB> culledOctreeBoxes;
    OctreeStats stats;

    lastFrame = static_cast<float>(glfwGetTime());

    // 4. THE RENDER LOOP
    while (!glfwWindowShouldClose(window)) {
        float currentFrame = static_cast<float>(glfwGetTime());
        deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;

        processInput(window);

        glClearColor(0.12f, 0.16f, 0.20f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        glm::mat4 projection = glm::perspective(glm::radians(camera.Zoom), (float)SCR_WIDTH / (float)SCR_HEIGHT, 0.1f, 120.0f);
        glm::mat4 view = camera.GetViewMatrix();

        // Update culling frustum unless frozen with 'F'
        if (!freezeFrustum) {
            activeFrustum.ExtractFromViewProjection(projection * view);
        }

        // Setup Blinn-Phong lighting
        litShader.use();
        glm::vec3 lightPos(std::sin(currentFrame * 0.4f) * 20.0f, 13.0f, std::cos(currentFrame * 0.4f) * 20.0f);
        glm::vec3 lightColor(1.0f, 1.0f, 1.0f);

        litShader.setVec3("light.position", lightPos);
        litShader.setVec3("light.ambient", lightColor * 0.25f);
        litShader.setVec3("light.diffuse", lightColor * 0.85f);
        litShader.setVec3("light.specular", lightColor);
        litShader.setVec3("viewPos", camera.Position);
        litShader.setMat4("projection", projection);
        litShader.setMat4("view", view);

        // Render objects: either through Octree Frustum Culling or brute-force all objects
        if (cullingEnabled) {
            octree.Query(activeFrustum, visibleNodes, stats);
            for (SceneNode* node : visibleNodes) {
                node->DrawSingle(litShader);
            }
        }
        else {
            stats.totalObjects = static_cast<int>(allRenderables.size());
            stats.renderedObjects = stats.totalObjects;
            stats.culledObjects = 0;
            stats.nodesCulled = 0;
            stats.totalOctreeNodes = octree.totalNodeCount;
            for (SceneNode* node : allRenderables) {
                node->DrawSingle(litShader);
            }
        }

        // Optional wireframe overlay of the Octree cells
        // Green = visible octants, Red = culled octants (best seen when Frustum is frozen with 'F')
        if (showOctreeWireframe) {
            octree.CollectWireframeBoxes(activeFrustum, visibleOctreeBoxes, culledOctreeBoxes);
            wireframeRenderer.DrawBoxes(visibleOctreeBoxes, view, projection, glm::vec3(0.2f, 0.9f, 0.35f));
            wireframeRenderer.DrawBoxes(culledOctreeBoxes, view, projection, glm::vec3(0.95f, 0.25f, 0.25f));
        }

        // Draw orbiting light sphere + inverted-color arrow
        lightVisualizer.Draw(view, projection, lightPos, lightColor, glm::vec3(0.0f, 0.0f, 0.0f), 1.8f);

        // Real-time telemetry in the console
        std::cout << "Rendered: " << stats.renderedObjects << "/" << stats.totalObjects
                  << " | Culled: " << stats.culledObjects
                  << " | Octree Skipped: " << stats.nodesCulled << "/" << stats.totalOctreeNodes
                  << " | [C]Cull:" << (cullingEnabled ? "ON " : "OFF")
                  << " [O]Octree:" << (showOctreeWireframe ? "ON " : "OFF")
                  << " [F]Freeze:" << (freezeFrustum ? "ON " : "OFF") << "   \r";

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glfwTerminate();
    firstMouse = true;
    cullingEnabled = true;
    showOctreeWireframe = true;
    freezeFrustum = false;
    return 0;
}

static void processInput(GLFWwindow* window) {
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);

    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS)
        camera.ProcessKeyboard(FORWARD, deltaTime);
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS)
        camera.ProcessKeyboard(BACKWARD, deltaTime);
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS)
        camera.ProcessKeyboard(LEFT, deltaTime);
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS)
        camera.ProcessKeyboard(RIGHT, deltaTime);
    if (glfwGetKey(window, GLFW_KEY_E) == GLFW_PRESS)
        camera.ProcessKeyboard(UP, deltaTime);
    if (glfwGetKey(window, GLFW_KEY_Q) == GLFW_PRESS)
        camera.ProcessKeyboard(DOWN, deltaTime);

    // Debounced toggle keys
    bool cPressed = glfwGetKey(window, GLFW_KEY_C) == GLFW_PRESS;
    if (cPressed && !cWasPressed) cullingEnabled = !cullingEnabled;
    cWasPressed = cPressed;

    bool oPressed = glfwGetKey(window, GLFW_KEY_O) == GLFW_PRESS;
    if (oPressed && !oWasPressed) showOctreeWireframe = !showOctreeWireframe;
    oWasPressed = oPressed;

    bool fPressed = glfwGetKey(window, GLFW_KEY_F) == GLFW_PRESS;
    if (fPressed && !fWasPressed) freezeFrustum = !freezeFrustum;
    fWasPressed = fPressed;
}

static void mouse_callback(GLFWwindow* window, double xposIn, double yposIn) {
    float xpos = static_cast<float>(xposIn);
    float ypos = static_cast<float>(yposIn);

    if (firstMouse) {
        lastX = xpos;
        lastY = ypos;
        firstMouse = false;
    }

    float xoffset = xpos - lastX;
    float yoffset = lastY - ypos;
    lastX = xpos;
    lastY = ypos;

    camera.ProcessMouseMovement(xoffset, yoffset);
}

static void scroll_callback(GLFWwindow* window, double xoffset, double yoffset) {
    camera.ProcessMouseScroll(static_cast<float>(yoffset));
}

static void framebuffer_size_callback(GLFWwindow* window, int width, int height) {
    glViewport(0, 0, width, height);
}
