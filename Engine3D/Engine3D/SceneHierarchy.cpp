#include "SceneManager.h"
#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <iostream>
#include <memory>
#include <vector>

#include "Camera.h"
#include "Shader.h"
#include "Mesh.h"
#include "Model.h"
#include "SceneNode.h"
#include "LightVisualizer.h"
#include "stb_image.h"

// Window dimensions
static const unsigned int SCR_WIDTH = 1000;
static const unsigned int SCR_HEIGHT = 700;

// Start camera slightly elevated and pulled back to see the entire hierarchy clearly
static Camera camera(glm::vec3(3.5f, 3.8f, 10.5f), glm::vec3(0.0f, 1.0f, 0.0f), -90.0f, -15.0f);

static float lastX = SCR_WIDTH / 2.0f;
static float lastY = SCR_HEIGHT / 2.0f;
static bool firstMouse = true;

static float deltaTime = 0.0f;
static float lastFrame = 0.0f;

// Interactive controls for the root TurntablePivot (to demonstrate parent->child propagation live)
static bool isPaused = false;
static bool spaceWasPressed = false;
static glm::vec3 turntableOffset(0.0f, 0.0f, 0.0f);
static float turntableManualYaw = 0.0f;
static float turntableManualTilt = 0.0f;

static void framebuffer_size_callback(GLFWwindow* window, int width, int height);
static void mouse_callback(GLFWwindow* window, double xpos, double ypos);
static void scroll_callback(GLFWwindow* window, double xoffset, double yoffset);
static void processInput(GLFWwindow* window);

// Helper to load a 2D texture with stb_image
static unsigned int loadTexture2D(const char* path) {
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

// Helper to build a reusable textured unit cube Mesh
static std::shared_ptr<Mesh> createTexturedCubeMesh(const char* texturePath) {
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
    tex.id = loadTexture2D(texturePath);
    tex.type = "texture_diffuse";
    tex.path = texturePath;

    return std::make_shared<Mesh>(cubeVertices, cubeIndices, std::vector<Texture>{ tex });
}

int RunSceneHierarchy() {
    // 1. Initialize GLFW (OpenGL 3.3 Core Profile)
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    // 2. Create Window
    GLFWwindow* window = glfwCreateWindow(SCR_WIDTH, SCR_HEIGHT, "Engine 3D - Hierarchical Scene Graph (h.i) [SPACE = Pause]", NULL, NULL);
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

    // Shaders & Light Visualizer
    Shader litShader("shaders/blinn_phong.vert", "shaders/blinn_phong.frag");
    Shader unlitOrangeShader("shaders/basic_unlit.vert", "shaders/basic_unlit.frag");
    LightVisualizer lightVisualizer;

    // Load shared GPU assets once
    auto woodCubeMesh = createTexturedCubeMesh("textures/wood.jpg");
    auto venenoModel = std::make_shared<Model>("models/venevo/venevo.obj");
    auto koenigseggModel = std::make_shared<Model>("models/koenigsegg/koenigsegg.obj");
    auto pyramidModel = std::make_shared<Model>("models/pyramid.obj", false);
    auto swordModel = std::make_shared<Model>("models/sword.ms3d", false);

    // BUILD THE HIERARCHICAL SCENE GRAPH
    SceneNode sceneRoot("SceneRoot");

    // Branch 1: Rotating Showroom Turntable
    // Uses an empty pivot node (uniform scale 1,1,1) so non-uniform scaling
    // of the wooden base doesn't squash the car or orbiting children.
    SceneNode* turntablePivot = sceneRoot.CreateChild("TurntablePivot");
    turntablePivot->localTransform.position = glm::vec3(0.0f, 0.0f, 0.0f);

    SceneNode* turntableBase = turntablePivot->CreateChild("TurntableBase");
    turntableBase->mesh = woodCubeMesh;
    turntableBase->localTransform.position = glm::vec3(0.0f, -0.15f, 0.0f);
    turntableBase->localTransform.scale = glm::vec3(5.2f, 0.3f, 5.2f);

    SceneNode* heroVeneno = turntablePivot->CreateChild("HeroVeneno");
    heroVeneno->model = venenoModel;
    heroVeneno->modelPath = "models/venevo/venevo.obj";
    heroVeneno->localTransform.position = glm::vec3(0.0f, 0.0f, 0.0f);
    heroVeneno->localTransform.scale = glm::vec3(0.1f, 0.1f, 0.1f);

    // Child of turntablePivot that orbits around the car
    SceneNode* orbitArmPivot = turntablePivot->CreateChild("OrbitArmPivot");
    orbitArmPivot->localTransform.position = glm::vec3(0.0f, 2.0f, 0.0f);

    // Child of orbitArmPivot (spins on its own axes while orbiting the car)
    SceneNode* satelliteCube = orbitArmPivot->CreateChild("SatelliteCube");
    satelliteCube->mesh = woodCubeMesh;
    satelliteCube->localTransform.position = glm::vec3(3.0f, 0.0f, 0.0f);
    satelliteCube->localTransform.scale = glm::vec3(0.65f, 0.65f, 0.65f);

    // Grandchild. Orbits around satelliteCube (4 levels deep in the hierarchy)
    // Uses Blinn-Phong lighting so its rotating faces catch the light clearly
    SceneNode* moonPyramid = satelliteCube->CreateChild("MoonPyramid");
    moonPyramid->model = pyramidModel;
    moonPyramid->modelPath = "models/pyramid.obj";
    moonPyramid->fallbackColor = glm::vec3(1.0f, 0.5f, 0.2f); // Classic orange, lit with Blinn-Phong
    moonPyramid->fallbackSpecular = glm::vec3(1.0f, 0.85f, 0.6f);
    moonPyramid->fallbackShininess = 64.0f;
    moonPyramid->localTransform.position = glm::vec3(1.8f, 0.0f, 0.0f);
    moonPyramid->localTransform.scale = glm::vec3(0.45f, 0.45f, 0.45f);

    // Sword prop floating above the Veneno, inheriting the turntable rotation
    // Uses basic_unlit (classic orange) because sword.ms3d references external .jpg files not present on disk
    SceneNode* floatingSword = turntablePivot->CreateChild("FloatingSword");
    floatingSword->model = swordModel;
    floatingSword->modelPath = "models/sword.ms3d";
    floatingSword->overrideShader = &unlitOrangeShader;
    floatingSword->localTransform.position = glm::vec3(0.0f, 2.4f, 0.0f);
    floatingSword->localTransform.scale = glm::vec3(0.06f, 0.06f, 0.06f);

    // Branch 2: Static Side Pedestal (reference frame)
    // Half-diagonal of a 5.2x5.2 square is ~3.68, so X = 8.2 keeps a clean gap even at corner rotation
    SceneNode* sideStandPivot = sceneRoot.CreateChild("SideStandPivot");
    sideStandPivot->localTransform.position = glm::vec3(8.2f, 0.0f, 0.0f);
    sideStandPivot->localTransform.rotation = glm::vec3(0.0f, -30.0f, 0.0f);

    SceneNode* sideStandBase = sideStandPivot->CreateChild("SideStandBase");
    sideStandBase->mesh = woodCubeMesh; // Reuses the same GPU cube mesh
    sideStandBase->localTransform.position = glm::vec3(0.0f, -0.15f, 0.0f);
    sideStandBase->localTransform.scale = glm::vec3(5.2f, 0.3f, 5.2f);

    SceneNode* staticKoenigsegg = sideStandPivot->CreateChild("StaticKoenigsegg");
    staticKoenigsegg->model = koenigseggModel;
    staticKoenigsegg->modelPath = "models/koenigsegg/koenigsegg.obj";
    staticKoenigsegg->localTransform.position = glm::vec3(0.0f, 0.0f, 0.0f);
    staticKoenigsegg->localTransform.scale = glm::vec3(0.1f, 0.1f, 0.1f);

    // Print the scene graph tree to the console so the hierarchy is immediately visible
    std::cout << "\n=== SCENE GRAPH HIERARCHY (" << sceneRoot.CountNodes() << " nodes) ===\n";
    sceneRoot.PrintHierarchy();
    std::cout << "Camera:    WASDQE = Move | Mouse = Look | Scroll = Zoom | ESC = Exit\n";
    std::cout << "Hierarchy: Arrows = Move Turntable (X/Y) | J/L = Rotate Yaw | U/O = Tilt | R = Reset | SPACE = Pause\n\n";

    float animTime = 0.0f;
    lastFrame = static_cast<float>(glfwGetTime());

    // 4. THE RENDER LOOP
    while (!glfwWindowShouldClose(window)) {
        float currentFrame = static_cast<float>(glfwGetTime());
        deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;

        processInput(window);

        if (!isPaused) {
            animTime += deltaTime;
        }

        // Apply interactive + animated transforms at different levels of the hierarchy
        turntablePivot->localTransform.position = turntableOffset;
        turntablePivot->localTransform.rotation.y = animTime * 20.0f + turntableManualYaw;
        turntablePivot->localTransform.rotation.z = turntableManualTilt;
        orbitArmPivot->localTransform.rotation.y = animTime * 55.0f;
        satelliteCube->localTransform.rotation.y = animTime * 90.0f;
        satelliteCube->localTransform.rotation.x = animTime * 45.0f;
        moonPyramid->localTransform.rotation.y = animTime * 140.0f;
        floatingSword->localTransform.position.y = 2.4f + std::sin(animTime * 2.5f) * 0.25f;

        // Propagate parent -> child world matrices across the entire scene graph
        sceneRoot.Update();

        std::cout << "Pos: [X: " << camera.Position.x
            << ", Y: " << camera.Position.y
            << ", Z: " << camera.Position.z
            << "] | " << (isPaused ? "PAUSED " : "RUNNING") << "      \r";

        glClearColor(0.15f, 0.22f, 0.25f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // Setup Blinn-Phong shader & orbiting light
        litShader.use();

        glm::vec3 lightTarget(2.5f, 0.5f, 0.0f);
        glm::vec3 lightPos(2.5f + std::sin(animTime * 0.6f) * 7.0f, 5.5f, std::cos(animTime * 0.6f) * 7.0f);
        glm::vec3 lightColor(1.0f, 1.0f, 1.0f);

        litShader.setVec3("light.position", lightPos);
        litShader.setVec3("light.ambient", lightColor * 0.25f);
        litShader.setVec3("light.diffuse", lightColor * 0.85f);
        litShader.setVec3("light.specular", lightColor);
        litShader.setVec3("viewPos", camera.Position);

        glm::mat4 projection = glm::perspective(glm::radians(camera.Zoom), (float)SCR_WIDTH / (float)SCR_HEIGHT, 0.1f, 150.0f);
        glm::mat4 view = camera.GetViewMatrix();

        // Update view/projection on the unlit shader as well (used by untextured props like sword.ms3d)
        unlitOrangeShader.use();
        unlitOrangeShader.setMat4("projection", projection);
        unlitOrangeShader.setMat4("view", view);

        litShader.use();
        litShader.setMat4("projection", projection);
        litShader.setMat4("view", view);

        // Draw the entire scene graph with a single root call!
        sceneRoot.Draw(litShader);

        // Draw the light sphere + inverted-color direction arrow
        lightVisualizer.Draw(view, projection, lightPos, lightColor, lightTarget, 1.2f);

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glfwTerminate();
    firstMouse = true;
    isPaused = false;
    turntableOffset = glm::vec3(0.0f);
    turntableManualYaw = 0.0f;
    turntableManualTilt = 0.0f;
    return 0;
}

static void processInput(GLFWwindow* window) {
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);

    // Camera movement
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

    // Interactive parent-node (TurntablePivot) translation & rotation
    const float moveSpeed = 3.0f * deltaTime;
    const float rotSpeed = 60.0f * deltaTime;

    if (glfwGetKey(window, GLFW_KEY_UP) == GLFW_PRESS)
        turntableOffset.y += moveSpeed;
    if (glfwGetKey(window, GLFW_KEY_DOWN) == GLFW_PRESS)
        turntableOffset.y -= moveSpeed;
    if (glfwGetKey(window, GLFW_KEY_LEFT) == GLFW_PRESS)
        turntableOffset.x -= moveSpeed;
    if (glfwGetKey(window, GLFW_KEY_RIGHT) == GLFW_PRESS)
        turntableOffset.x += moveSpeed;

    if (glfwGetKey(window, GLFW_KEY_J) == GLFW_PRESS)
        turntableManualYaw += rotSpeed;
    if (glfwGetKey(window, GLFW_KEY_L) == GLFW_PRESS)
        turntableManualYaw -= rotSpeed;
    if (glfwGetKey(window, GLFW_KEY_U) == GLFW_PRESS)
        turntableManualTilt += rotSpeed;
    if (glfwGetKey(window, GLFW_KEY_O) == GLFW_PRESS)
        turntableManualTilt -= rotSpeed;

    if (glfwGetKey(window, GLFW_KEY_R) == GLFW_PRESS) {
        turntableOffset = glm::vec3(0.0f);
        turntableManualYaw = 0.0f;
        turntableManualTilt = 0.0f;
    }

    bool spacePressed = glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS;
    if (spacePressed && !spaceWasPressed) {
        isPaused = !isPaused;
    }
    spaceWasPressed = spacePressed;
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
