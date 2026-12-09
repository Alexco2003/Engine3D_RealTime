#ifndef GUI_SYSTEM_H
#define GUI_SYSTEM_H

#include <GLFW/glfw3.h>
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

// 2D GUI System wrapper around Dear ImGui (Requirement i)
// Handles initialization, dark theme styling, frame lifecycle, and input capture queries.
class GuiSystem {
public:
    bool Init(GLFWwindow* window) {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();

        ImGuiIO& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        io.IniFilename = nullptr; // Always open panels at their clean predefined layout (no imgui.ini clutter)

        // Clean modern dark theme with subtle rounding
        ImGui::StyleColorsDark();
        ImGuiStyle& style = ImGui::GetStyle();
        style.WindowRounding = 6.0f;
        style.FrameRounding = 4.0f;
        style.GrabRounding = 4.0f;
        style.WindowBorderSize = 1.0f;
        style.Colors[ImGuiCol_WindowBg] = ImVec4(0.09f, 0.11f, 0.14f, 0.90f);
        style.Colors[ImGuiCol_TitleBgActive] = ImVec4(0.16f, 0.29f, 0.44f, 1.0f);

        // Install GLFW & OpenGL 3.3 Core backends (install_callbacks = true chains with existing callbacks)
        ImGui_ImplGlfw_InitForOpenGL(window, true);
        ImGui_ImplOpenGL3_Init("#version 330 core");

        initialized = true;
        return true;
    }

    void BeginFrame() {
        if (!initialized) return;
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
    }

    void EndFrame() {
        if (!initialized) return;
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    }

    void Shutdown() {
        if (!initialized) return;
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
        initialized = false;
    }

    bool WantCaptureMouse() const {
        return initialized && ImGui::GetIO().WantCaptureMouse;
    }

    bool WantCaptureKeyboard() const {
        return initialized && ImGui::GetIO().WantCaptureKeyboard;
    }

private:
    bool initialized = false;
};

#endif
