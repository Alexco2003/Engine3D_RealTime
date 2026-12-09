#include "SceneManager.h"
#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <cstring>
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
#include "GuiSystem.h"

// Window dimensions
static const unsigned int SCR_WIDTH = 1280;
static const unsigned int SCR_HEIGHT = 760;

static Camera camera(glm::vec3(0.0f, 4.5f, 14.0f), glm::vec3(0.0f, 1.0f, 0.0f), -90.0f, -15.0f);

static float lastX = SCR_WIDTH / 2.0f;
static float lastY = SCR_HEIGHT / 2.0f;
static bool firstMouse = true;

static float deltaTime = 0.0f;
static float lastFrame = 0.0f;

// Start in GUI cursor mode so menus, buttons, lists, and edit boxes are immediately clickable.
// Press TAB at any time to toggle between GUI Mode and FPS Camera Mode
static bool guiMode = true;
static bool tabWasPressed = false;
static GuiSystem* activeGui = nullptr;

static void framebuffer_size_callback(GLFWwindow* window, int width, int height);
static void mouse_callback(GLFWwindow* window, double xpos, double ypos);
static void scroll_callback(GLFWwindow* window, double xoffset, double yoffset);
static void processInput(GLFWwindow* window);

// Recursively renders the Scene Graph inside an ImGui Tree/List panel
static void drawHierarchyTreeGui(SceneNode* node, SceneNode*& selectedNode) {
    if (!node) return;

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_DefaultOpen;
    if (node->children.empty()) {
        flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    }
    if (selectedNode == node) {
        flags |= ImGuiTreeNodeFlags_Selected;
    }

    std::string label = node->name;
    if (!node->visible) {
        label += " [Hidden]";
    }

    bool opened = ImGui::TreeNodeEx(static_cast<void*>(node), flags, "%s", label.c_str());

    if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) {
        selectedNode = node;
    }

    if (opened && !node->children.empty()) {
        for (auto& child : node->children) {
            drawHierarchyTreeGui(child.get(), selectedNode);
        }
        ImGui::TreePop();
    }
}

int RunSceneGUI() {
    // 1. Initialize GLFW (OpenGL 3.3 Core Profile)
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    // 2. Create Window
    GLFWwindow* window = glfwCreateWindow(SCR_WIDTH, SCR_HEIGHT, "Engine 3D - 2D GUI System & Scene Inspector [TAB = Toggle FPS/GUI Mode]", NULL, NULL);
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

    // Start with cursor visible for 2D GUI interaction
    guiMode = true;
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);

    // 3. Load GLAD
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::cout << "Error loading GLAD" << std::endl;
        return -1;
    }

    glEnable(GL_DEPTH_TEST);

    // Initialize 2D GUI System (Dear ImGui)
    GuiSystem gui;
    gui.Init(window);
    activeGui = &gui;

    // Shaders & visual helpers
    Shader litShader("shaders/blinn_phong.vert", "shaders/blinn_phong.frag");
    Shader unlitOrangeShader("shaders/basic_unlit.vert", "shaders/basic_unlit.frag");
    LightVisualizer lightVisualizer;
    WireframeBoxRenderer wireframeRenderer;

    // Editable XML scene path buffer (for Edit Box)
    char xmlPathBuf[256] = "scenes/demo_scene.xml";
    std::string statusMessage = "Loaded scenes/demo_scene.xml";

    auto scene = XmlSceneLoader::LoadFromFile(xmlPathBuf, &unlitOrangeShader);
    if (!scene) {
        std::cout << "Failed to load XML scene: " << xmlPathBuf << std::endl;
        gui.Shutdown();
        activeGui = nullptr;
        glfwTerminate();
        return -1;
    }

    // Apply camera settings from XML
    auto resetCameraToScene = [&](const LoadedXmlScene& s) {
        camera = Camera(s.cameraPos, glm::vec3(0.0f, 1.0f, 0.0f), s.cameraYaw, s.cameraPitch);
        camera.MovementSpeed = s.cameraSpeed;
        camera.Zoom = s.cameraFov;
    };
    resetCameraToScene(*scene);

    // GUI panel visibility flags (controlled from Top Menu Bar -> View)
    bool showHierarchyPanel = true;
    bool showInspectorPanel = true;
    bool showHudPanel = true;
    bool showControlsPanel = true;

    // Engine runtime toggles
    bool isPaused = false;
    bool cullingEnabled = scene->octreeConfig.enabled;
    bool showOctree = false;
    bool freezeFrustum = false;
    bool showLightGizmo = true;

    // Currently selected node in the Scene Hierarchy list
    SceneNode* selectedNode = scene->root->FindNode("TurntablePivot");
    if (!selectedNode) selectedNode = scene->root.get();

    char nodeNameBuf[128] = "";
    SceneNode* lastEditedNode = nullptr;

    Frustum frustum;
    std::vector<SceneNode*> visibleNodes;
    std::vector<AABB> visibleBoxes;
    std::vector<AABB> culledBoxes;
    OctreeStats stats;

    float animTime = 0.0f;
    lastFrame = static_cast<float>(glfwGetTime());

    std::cout << "\n=== 2D GUI SYSTEM & SCENE INSPECTOR ===\n";
    std::cout << "Press TAB to switch between GUI Cursor Mode and FPS Camera Mode (WASDQE + Mouse).\n\n";

    // 4. THE RENDER LOOP
    while (!glfwWindowShouldClose(window)) {
        float currentFrame = static_cast<float>(glfwGetTime());
        deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;

        processInput(window);

        if (!isPaused) {
            animTime += deltaTime;
        }

        // Apply per-node animations from XML
        for (const auto& anim : scene->nodeAnims) {
            if (anim.node) {
                anim.node->localTransform.rotation = anim.baseRotation + anim.spinSpeed * animTime;
                if (anim.bobAmplitude != 0.0f) {
                    anim.node->localTransform.position.y = anim.basePosY + std::sin(animTime * anim.bobSpeed) * anim.bobAmplitude;
                }
            }
        }

        // Propagate transforms & rebuild renderables/octree
        scene->root->Update();
        scene->allRenderables.clear();
        scene->root->CollectRenderables(scene->allRenderables);

        if (cullingEnabled || showOctree) {
            scene->octree.Build(
                scene->octreeConfig.worldBounds,
                scene->allRenderables,
                scene->octreeConfig.maxDepth,
                scene->octreeConfig.maxObjectsPerNode
            );
        }

        // Clear 3D buffers
        glClearColor(scene->clearColor.r, scene->clearColor.g, scene->clearColor.b, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        int fbWidth = SCR_WIDTH, fbHeight = SCR_HEIGHT;
        glfwGetFramebufferSize(window, &fbWidth, &fbHeight);
        float aspect = (fbHeight > 0) ? (float)fbWidth / (float)fbHeight : 1.0f;

        glm::mat4 projection = glm::perspective(glm::radians(camera.Zoom), aspect, 0.1f, 150.0f);
        glm::mat4 view = camera.GetViewMatrix();
        if (!freezeFrustum) {
            frustum.ExtractFromViewProjection(projection * view);
        }

        unlitOrangeShader.use();
        unlitOrangeShader.setMat4("projection", projection);
        unlitOrangeShader.setMat4("view", view);

        // Compute light position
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

        // Render 3D scene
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
            stats.nodesCulled = 0;
            stats.totalOctreeNodes = scene->octree.totalNodeCount;
        }

        if (showOctree) {
            scene->octree.CollectWireframeBoxes(frustum, visibleBoxes, culledBoxes);
            wireframeRenderer.DrawBoxes(visibleBoxes, view, projection, glm::vec3(0.2f, 0.9f, 0.35f));
            wireframeRenderer.DrawBoxes(culledBoxes, view, projection, glm::vec3(0.95f, 0.25f, 0.25f));
        }

        if (showLightGizmo) {
            lightVisualizer.Draw(view, projection, lightPos, scene->light.color, scene->light.target, 1.2f);
        }

        // 2D GUI RENDERING (Menus, Text, Buttons, Lists, Edit Boxes)
        gui.BeginFrame();

        // Helper to load any XML scene path and refresh selection/camera
        auto loadXmlScene = [&](const char* path) {
            auto reloaded = XmlSceneLoader::LoadFromFile(path, &unlitOrangeShader);
            if (reloaded) {
                scene = std::move(reloaded);
                resetCameraToScene(*scene);
                selectedNode = (!scene->root->children.empty()) ? scene->root->children[0].get() : scene->root.get();
                lastEditedNode = nullptr;
                animTime = 0.0f;
                cullingEnabled = scene->octreeConfig.enabled;
                statusMessage = std::string("Loaded: ") + path;
            }
            else {
                statusMessage = std::string("Failed to load: ") + path;
            }
        };

        // 1. TOP MAIN MENU BAR (Menus)
        if (ImGui::BeginMainMenuBar()) {
            if (ImGui::BeginMenu("File")) {
                if (ImGui::MenuItem("Reload Current XML")) {
                    loadXmlScene(xmlPathBuf);
                }
                if (ImGui::BeginMenu("Load Preset Scene")) {
                    if (ImGui::MenuItem("scenes/demo_scene.xml (Showroom)")) {
                        strncpy_s(xmlPathBuf, sizeof(xmlPathBuf), "scenes/demo_scene.xml", _TRUNCATE);
                        loadXmlScene(xmlPathBuf);
                    }
                    if (ImGui::MenuItem("scenes/demo_scene_2.xml (Night Neon Arena)")) {
                        strncpy_s(xmlPathBuf, sizeof(xmlPathBuf), "scenes/demo_scene_2.xml", _TRUNCATE);
                        loadXmlScene(xmlPathBuf);
                    }
                    ImGui::EndMenu();
                }
                ImGui::Separator();
                if (ImGui::MenuItem("Exit Scene", "ESC")) {
                    glfwSetWindowShouldClose(window, true);
                }
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("View")) {
                ImGui::MenuItem("Scene Hierarchy (List)", nullptr, &showHierarchyPanel);
                ImGui::MenuItem("Node Inspector (Edit Boxes)", nullptr, &showInspectorPanel);
                ImGui::MenuItem("Scene & Light Controls", nullptr, &showControlsPanel);
                ImGui::MenuItem("Performance & Culling HUD", nullptr, &showHudPanel);
                ImGui::Separator();
                ImGui::MenuItem("Octree Wireframe", nullptr, &showOctree);
                ImGui::MenuItem("Light Sphere & Arrow", nullptr, &showLightGizmo);
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Camera")) {
                if (ImGui::MenuItem("Reset Camera")) {
                    resetCameraToScene(*scene);
                }
                if (ImGui::MenuItem(guiMode ? "Switch to FPS Mode" : "Switch to GUI Mode", "TAB")) {
                    guiMode = !guiMode;
                    firstMouse = true;
                    glfwSetInputMode(window, GLFW_CURSOR, guiMode ? GLFW_CURSOR_NORMAL : GLFW_CURSOR_DISABLED);
                }
                ImGui::EndMenu();
            }

            // Right-aligned mode indicator text inside the menu bar
            ImGui::SameLine(ImGui::GetWindowWidth() - 250.0f);
            ImGui::TextColored(
                guiMode ? ImVec4(0.3f, 0.9f, 0.5f, 1.0f) : ImVec4(1.0f, 0.75f, 0.25f, 1.0f),
                guiMode ? "[GUI MODE - Press TAB for FPS]" : "[FPS MODE - Press TAB for GUI]"
            );
            ImGui::EndMainMenuBar();
        }

        // 2. SCENE HIERARCHY PANEL
        if (showHierarchyPanel) {
            ImGui::SetNextWindowPos(ImVec2(12, 34), ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowSize(ImVec2(325, 315), ImGuiCond_FirstUseEver);
            if (ImGui::Begin("Scene Hierarchy", &showHierarchyPanel)) {
                ImGui::Text("Scene: %s", scene->name.c_str());
                ImGui::TextDisabled("Click any node to inspect/edit:");
                ImGui::Separator();
                drawHierarchyTreeGui(scene->root.get(), selectedNode);
            }
            ImGui::End();
        }

        // 3. SCENE & LIGHT CONTROLS PANEL (Edit Box + Buttons + Sliders)
        if (showControlsPanel) {
            ImGui::SetNextWindowPos(ImVec2(12, 361), ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowSize(ImVec2(325, 385), ImGuiCond_FirstUseEver);
            if (ImGui::Begin("Scene & Light Controls", &showControlsPanel)) {
                // XML File Path Edit Box + Load Button
                ImGui::Text("XML Scene Path:");
                ImGui::SetNextItemWidth(-1.0f);
                ImGui::InputText("##XmlPath", xmlPathBuf, sizeof(xmlPathBuf));
                if (ImGui::Button("Load / Reload XML", ImVec2(-1.0f, 0.0f))) {
                    loadXmlScene(xmlPathBuf);
                }
                ImGui::TextWrapped("%s", statusMessage.c_str());

                ImGui::Separator();
                // Animation & Culling Buttons
                if (ImGui::Button(isPaused ? "Resume Animation" : "Pause Animation", ImVec2(-1.0f, 0.0f))) {
                    isPaused = !isPaused;
                }
                if (ImGui::Button("Reset Camera", ImVec2(-1.0f, 0.0f))) {
                    resetCameraToScene(*scene);
                }

                ImGui::Checkbox("Octree Frustum Culling", &cullingEnabled);
                ImGui::Checkbox("Show Octree Wireframe", &showOctree);
                ImGui::Checkbox("Freeze Culling Frustum", &freezeFrustum);
                if (ImGui::Checkbox("V-Sync", &g_VSyncEnabled)) {
                    glfwSwapInterval(g_VSyncEnabled ? 1 : 0);
                }

                ImGui::Separator();
                // Light Controls
                ImGui::Text("Blinn-Phong Light:");
                ImGui::ColorEdit3("Light Color", glm::value_ptr(scene->light.color));
                if (ImGui::Checkbox("Orbit Light", &scene->light.orbit)) {
                    // Keep the light at its current position when stopping orbit
                    if (!scene->light.orbit) {
                        scene->light.position = lightPos;
                    }
                }
                ImGui::SameLine();
                if (ImGui::Button("Reset Light Pos")) {
                    scene->light.position = scene->light.initialPosition;
                }
                if (scene->light.orbit) {
                    ImGui::SliderFloat("Orbit Radius", &scene->light.orbitRadius, 2.0f, 20.0f);
                    ImGui::SliderFloat("Orbit Speed", &scene->light.orbitSpeed, 0.0f, 2.5f);
                }
                else {
                    ImGui::DragFloat3("Light Pos", glm::value_ptr(scene->light.position), 0.1f);
                }
            }
            ImGui::End();
        }

        // 4. NODE INSPECTOR PANEL (Edit Boxes for Name, Position, Rotation, Scale, Color)
        if (showInspectorPanel) {
            ImGui::SetNextWindowPos(ImVec2(SCR_WIDTH - 332.0f, 34.0f), ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowSize(ImVec2(320, 400), ImGuiCond_FirstUseEver);
            if (ImGui::Begin("Node Inspector", &showInspectorPanel)) {
                if (selectedNode) {
                    // Sync text edit buffer whenever selection changes
                    if (lastEditedNode != selectedNode) {
                        strncpy_s(nodeNameBuf, sizeof(nodeNameBuf), selectedNode->name.c_str(), _TRUNCATE);
                        lastEditedNode = selectedNode;
                    }

                    // Edit Box: Rename Node
                    ImGui::Text("Node Name:");
                    if (ImGui::InputText("##NodeName", nodeNameBuf, sizeof(nodeNameBuf))) {
                        selectedNode->name = nodeNameBuf;
                    }

                    ImGui::Checkbox("Visible", &selectedNode->visible);
                    if (ImGui::Button("Reset to XML Default")) {
                        selectedNode->localTransform = selectedNode->initialTransform;
                        for (auto& anim : scene->nodeAnims) {
                            if (anim.node == selectedNode) {
                                anim.baseRotation = selectedNode->initialTransform.rotation;
                                anim.basePosY = selectedNode->initialTransform.position.y;
                            }
                        }
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("Reset Identity")) {
                        selectedNode->localTransform.position = glm::vec3(0.0f);
                        selectedNode->localTransform.rotation = glm::vec3(0.0f);
                        selectedNode->localTransform.scale = glm::vec3(1.0f);
                    }

                    ImGui::Separator();
                    ImGui::Text("Local Transform:");
                    ImGui::DragFloat3("Position", glm::value_ptr(selectedNode->localTransform.position), 0.05f);
                    ImGui::DragFloat3("Rotation", glm::value_ptr(selectedNode->localTransform.rotation), 0.5f);
                    ImGui::DragFloat3("Scale", glm::value_ptr(selectedNode->localTransform.scale), 0.02f, 0.005f, 20.0f);

                    // Keep animated baseRotation/basePosY in sync if the user edits an animated node
                    for (auto& anim : scene->nodeAnims) {
                        if (anim.node == selectedNode) {
                            if (ImGui::IsItemActive() || ImGui::IsItemDeactivatedAfterEdit()) {
                                anim.basePosY = selectedNode->localTransform.position.y;
                            }
                        }
                    }

                    ImGui::Separator();
                    ImGui::Text("Material:");
                    ImGui::Checkbox("Override Material Color", &selectedNode->overrideMaterialColor);
                    ImGui::ColorEdit3("Base Color", glm::value_ptr(selectedNode->fallbackColor));
                    ImGui::SliderFloat("Shininess", &selectedNode->fallbackShininess, 2.0f, 128.0f);

                    ImGui::Separator();
                    ImGui::TextDisabled("Children: %zu | Model: %s",
                        selectedNode->children.size(),
                        selectedNode->modelPath.empty() ? (selectedNode->mesh ? "Procedural Mesh" : "Group/Pivot") : selectedNode->modelPath.c_str());
                }
                else {
                    ImGui::TextDisabled("No node selected.");
                }
            }
            ImGui::End();
        }

        // 5. PERFORMANCE & CULLING HUD (Text Overlay)
        if (showHudPanel) {
            ImGui::SetNextWindowPos(ImVec2(SCR_WIDTH - 332.0f, 446.0f), ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowSize(ImVec2(320, 175), ImGuiCond_FirstUseEver);
            if (ImGui::Begin("Performance & Culling HUD", &showHudPanel)) {
                float fps = (deltaTime > 0.00001f) ? (1.0f / deltaTime) : 0.0f;
                ImGui::Text("FPS: %.1f (%.2f ms)", fps, deltaTime * 1000.0f);
                ImGui::Separator();
                ImGui::Text("Camera Pos: (%.2f, %.2f, %.2f)", camera.Position.x, camera.Position.y, camera.Position.z);
                ImGui::Text("Yaw: %.1f | Pitch: %.1f | FOV: %.1f", camera.Yaw, camera.Pitch, camera.Zoom);
                ImGui::Separator();
                ImGui::Text("Objects Rendered: %d / %d", stats.renderedObjects, stats.totalObjects);
                ImGui::Text("Objects Culled:   %d", stats.culledObjects);
                ImGui::Text("Octree Skipped:   %d / %d", stats.nodesCulled, stats.totalOctreeNodes);
            }
            ImGui::End();
        }

        gui.EndFrame();

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    gui.Shutdown();
    activeGui = nullptr;
    glfwTerminate();
    firstMouse = true;
    guiMode = true;
    return 0;
}

static void processInput(GLFWwindow* window) {
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);

    // TAB toggles between GUI Cursor Mode and FPS Camera Mode
    bool tabPressed = glfwGetKey(window, GLFW_KEY_TAB) == GLFW_PRESS;
    if (tabPressed && !tabWasPressed) {
        guiMode = !guiMode;
        firstMouse = true;
        glfwSetInputMode(window, GLFW_CURSOR, guiMode ? GLFW_CURSOR_NORMAL : GLFW_CURSOR_DISABLED);
    }
    tabWasPressed = tabPressed;

    // Only move camera with WASDQE when NOT typing inside a GUI Edit Box
    if (!guiMode || (activeGui && !activeGui->WantCaptureKeyboard())) {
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
    }
}

static void mouse_callback(GLFWwindow* window, double xposIn, double yposIn) {
    // Do not rotate camera while interacting with 2D GUI
    if (guiMode) return;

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
    if (guiMode && activeGui && activeGui->WantCaptureMouse())
        return;
    camera.ProcessMouseScroll(static_cast<float>(yoffset));
}

static void framebuffer_size_callback(GLFWwindow* window, int width, int height) {
    glViewport(0, 0, width, height);
}
