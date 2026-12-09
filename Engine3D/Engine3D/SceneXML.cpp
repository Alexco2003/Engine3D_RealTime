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
#include "Frustum.h"
#include "Octree.h"
#include "LightVisualizer.h"
#include "XmlSceneLoader.h"

// Window dimensions
static const unsigned int SCR_WIDTH = 1000;
static const unsigned int SCR_HEIGHT = 700;

static Camera camera(glm::vec3(0.0f, 4.5f, 14.0f), glm::vec3(0.0f, 1.0f, 0.0f), -90.0f, -15.0f);

static float lastX = SCR_WIDTH / 2.0f;
static float lastY = SCR_HEIGHT / 2.0f;
static bool firstMouse = true;

static float deltaTime = 0.0f;
static float lastFrame = 0.0f;

// Interactive toggles
static bool isPaused = false;
static bool cullingEnabled = true;
static bool showOctree = false;
static bool freezeFrustum = false;
static bool reloadRequested = false;

static bool spaceWasPressed = false;
static bool cWasPressed = false;
static bool oWasPressed = false;
static bool fWasPressed = false;
static bool rWasPressed = false;

static void framebuffer_size_callback(GLFWwindow* window, int width, int height);
static void mouse_callback(GLFWwindow* window, double xpos, double ypos);
static void scroll_callback(GLFWwindow* window, double xoffset, double yoffset);
static void processInput(GLFWwindow* window);

int RunSceneXML() {
    const std::string xmlPath = "scenes/demo_scene.xml";

    // 1. Initialize GLFW (OpenGL 3.3 Core Profile)
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    // 2. Create Window
    GLFWwindow* window = glfwCreateWindow(SCR_WIDTH, SCR_HEIGHT, "Engine 3D - XML Scene Loader [R=Reload XML | C=Cull | O=Octree | F=Freeze]", NULL, NULL);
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

    Shader litShader("shaders/blinn_phong.vert", "shaders/blinn_phong.frag");
    Shader unlitOrangeShader("shaders/basic_unlit.vert", "shaders/basic_unlit.frag");
    LightVisualizer lightVisualizer;
    WireframeBoxRenderer wireframeRenderer;

    // Load the entire scene from our custom XML format
    auto scene = XmlSceneLoader::LoadFromFile(xmlPath, &unlitOrangeShader);
    if (!scene) {
        std::cout << "Failed to load XML scene: " << xmlPath << std::endl;
        glfwTerminate();
        return -1;
    }

    // Apply camera & octree settings loaded from XML
    auto applySceneCamera = [&](const LoadedXmlScene& s) {
        camera = Camera(s.cameraPos, glm::vec3(0.0f, 1.0f, 0.0f), s.cameraYaw, s.cameraPitch);
        camera.MovementSpeed = s.cameraSpeed;
        camera.Zoom = s.cameraFov;
        cullingEnabled = s.octreeConfig.enabled;
    };
    applySceneCamera(*scene);

    auto printSceneSummary = [&](const LoadedXmlScene& s) {
        std::cout << "\n=== LOADED XML SCENE: \"" << s.name << "\" (" << xmlPath << ") ===\n";
        std::cout << "Nodes: " << s.root->CountNodes()
                  << " | Renderables: " << s.allRenderables.size()
                  << " | Octree Cells: " << s.octree.totalNodeCount << "\n";
        s.root->PrintHierarchy();
        std::cout << "Controls: WASDQE = Fly | Mouse = Look | Scroll = Zoom | ESC = Exit\n";
        std::cout << "Actions:  R = Hot-Reload XML | SPACE = Pause | C = Culling | O = Octree | F = Freeze Frustum\n\n";
    };
    printSceneSummary(*scene);

    Frustum frustum;
    std::vector<SceneNode*> visibleNodes;
    std::vector<AABB> visibleBoxes;
    std::vector<AABB> culledBoxes;
    OctreeStats stats;

    float animTime = 0.0f;
    lastFrame = static_cast<float>(glfwGetTime());

    // 4. THE RENDER LOOP
    while (!glfwWindowShouldClose(window)) {
        float currentFrame = static_cast<float>(glfwGetTime());
        deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;

        processInput(window);

        // Hot-reload XML from disk when user presses 'R'
        if (reloadRequested) {
            reloadRequested = false;
            auto reloaded = XmlSceneLoader::LoadFromFile(xmlPath, &unlitOrangeShader);
            if (reloaded) {
                scene = std::move(reloaded);
                applySceneCamera(*scene);
                animTime = 0.0f;
                printSceneSummary(*scene);
            }
        }

        if (!isPaused) {
            animTime += deltaTime;
        }

        // Apply per-node 3-axis spin & vertical bobbing animations configured in XML
        for (const auto& anim : scene->nodeAnims) {
            if (anim.node) {
                anim.node->localTransform.rotation = anim.baseRotation + anim.spinSpeed * animTime;
                if (anim.bobAmplitude != 0.0f) {
                    anim.node->localTransform.position.y = anim.basePosY + std::sin(animTime * anim.bobSpeed) * anim.bobAmplitude;
                }
            }
        }

        // Update hierarchical transforms & world AABBs
        scene->root->Update();

        // Keep Octree up to date with animated nodes
        if (cullingEnabled || showOctree) {
            scene->octree.Build(
                scene->octreeConfig.worldBounds,
                scene->allRenderables,
                scene->octreeConfig.maxDepth,
                scene->octreeConfig.maxObjectsPerNode
            );
        }

        glClearColor(scene->clearColor.r, scene->clearColor.g, scene->clearColor.b, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        glm::mat4 projection = glm::perspective(glm::radians(camera.Zoom), (float)SCR_WIDTH / (float)SCR_HEIGHT, 0.1f, 150.0f);
        glm::mat4 view = camera.GetViewMatrix();
        if (!freezeFrustum) {
            frustum.ExtractFromViewProjection(projection * view);
        }

        // Keep the unlit shader's view/projection matrices updated for any shader="unlit" XML nodes
        unlitOrangeShader.use();
        unlitOrangeShader.setMat4("projection", projection);
        unlitOrangeShader.setMat4("view", view);

        // Compute light position (static or orbiting based on XML <Light> config)
        glm::vec3 lightPos = scene->light.position;
        if (scene->light.orbit) {
            lightPos = glm::vec3(
                scene->light.target.x + std::sin(animTime * scene->light.orbitSpeed) * scene->light.orbitRadius,
                scene->light.position.y,
                scene->light.target.z + std::cos(animTime * scene->light.orbitSpeed) * scene->light.orbitRadius
            );
        }

        litShader.use();
        litShader.setVec3("light.position", lightPos);
        litShader.setVec3("light.ambient", scene->light.color * scene->light.ambient);
        litShader.setVec3("light.diffuse", scene->light.color * scene->light.diffuse);
        litShader.setVec3("light.specular", scene->light.color * scene->light.specular);
        litShader.setVec3("viewPos", camera.Position);
        litShader.setMat4("projection", projection);
        litShader.setMat4("view", view);

        // Render via Octree Frustum Culling or direct Scene Graph traversal
        if (cullingEnabled) {
            scene->octree.Query(frustum, visibleNodes, stats);
            for (SceneNode* node : visibleNodes) {
                node->DrawSingle(litShader);
            }
        }
        else {
            scene->root->Draw(litShader);
            stats.totalObjects = static_cast<int>(scene->allRenderables.size());
            stats.renderedObjects = stats.totalObjects;
            stats.culledObjects = 0;
        }

        if (showOctree) {
            scene->octree.CollectWireframeBoxes(frustum, visibleBoxes, culledBoxes);
            wireframeRenderer.DrawBoxes(visibleBoxes, view, projection, glm::vec3(0.2f, 0.9f, 0.35f));
            wireframeRenderer.DrawBoxes(culledBoxes, view, projection, glm::vec3(0.95f, 0.25f, 0.25f));
        }

        // Draw light sphere + inverted-color direction arrow
        lightVisualizer.Draw(view, projection, lightPos, scene->light.color, scene->light.target, 1.2f);

        std::cout << "XML: " << scene->name
                  << " | Rendered: " << stats.renderedObjects << "/" << stats.totalObjects
                  << " | [C]Cull:" << (cullingEnabled ? "ON " : "OFF")
                  << " [O]Octree:" << (showOctree ? "ON " : "OFF")
                  << " [F]Freeze:" << (freezeFrustum ? "ON " : "OFF")
                  << " [R]Reload   \r";

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glfwTerminate();
    firstMouse = true;
    isPaused = false;
    showOctree = false;
    freezeFrustum = false;
    reloadRequested = false;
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

    bool spacePressed = glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS;
    if (spacePressed && !spaceWasPressed) isPaused = !isPaused;
    spaceWasPressed = spacePressed;

    bool cPressed = glfwGetKey(window, GLFW_KEY_C) == GLFW_PRESS;
    if (cPressed && !cWasPressed) cullingEnabled = !cullingEnabled;
    cWasPressed = cPressed;

    bool oPressed = glfwGetKey(window, GLFW_KEY_O) == GLFW_PRESS;
    if (oPressed && !oWasPressed) showOctree = !showOctree;
    oWasPressed = oPressed;

    bool fPressed = glfwGetKey(window, GLFW_KEY_F) == GLFW_PRESS;
    if (fPressed && !fWasPressed) freezeFrustum = !freezeFrustum;
    fWasPressed = fPressed;

    bool rPressed = glfwGetKey(window, GLFW_KEY_R) == GLFW_PRESS;
    if (rPressed && !rWasPressed) reloadRequested = true;
    rWasPressed = rPressed;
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
