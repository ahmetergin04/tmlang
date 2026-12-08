#include <iostream>

#include <GLFW/glfw3.h>
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include "debugger.h"

int Debugger::run_gui() {
    if (!glfwInit()) {
        std::cerr << "Cannot start the debugger: GLFW could not be initialized.\n";
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
    GLFWwindow* window = glfwCreateWindow(1280, 800, "tmlang debugger", nullptr, nullptr);
    if (!window) {
        std::cerr << "Cannot start the debugger: the window could not be created.\n";
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 130");

    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        draw();

        ImGui::Render();
        int width, height;
        glfwGetFramebufferSize(window, &width, &height);
        glViewport(0, 0, width, height);
        glClearColor(0.1f, 0.1f, 0.12f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}

constexpr ImGuiWindowFlags panel_flags =
    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;

static void place_panel(ImVec2 position, ImVec2 size) {
    ImGui::SetNextWindowPos(position);
    ImGui::SetNextWindowSize(size);
}

void Debugger::draw() {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImVec2 origin = viewport->WorkPos;
    ImVec2 area = viewport->WorkSize;
    float controls_height = 2 * ImGui::GetFrameHeight() + 2 * ImGui::GetStyle().WindowPadding.y;
    float source_width = area.x * 0.6f;

    place_panel(origin, ImVec2(area.x, controls_height));
    draw_controls();

    place_panel(ImVec2(origin.x, origin.y + controls_height), ImVec2(source_width, area.y - controls_height));
    draw_source();
}

void Debugger::draw_controls() {
    ImGui::Begin("Controls", nullptr, panel_flags);

    ImGui::BeginDisabled(status != DebugStatus::READY);
    if (ImGui::Button("Step")) step();
    ImGui::EndDisabled();

    ImGui::SameLine();
    ImGui::BeginDisabled();
    ImGui::Button("Continue");
    ImGui::EndDisabled();

    ImGui::SameLine();
    if (ImGui::Button("Reset")) reset();

    ImGui::SameLine();
    ImGui::TextUnformatted(status_text.c_str());
    ImGui::End();
}

void Debugger::draw_source() {
    ImGui::Begin(("Source: " + path).c_str(), nullptr, panel_flags);
    source_view.Render("source");
    ImGui::End();
}
