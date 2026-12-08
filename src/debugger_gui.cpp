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

void Debugger::draw() {
    draw_controls();
    draw_source();
}

void Debugger::draw_controls() {
    ImVec2 area = ImGui::GetMainViewport()->WorkSize;
    ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(area.x - 20, 60), ImGuiCond_FirstUseEver);
    ImGui::Begin("Controls");

    ImGui::BeginDisabled();
    ImGui::Button("Step");
    ImGui::SameLine();
    ImGui::Button("Continue");
    ImGui::SameLine();
    ImGui::Button("Reset");
    ImGui::EndDisabled();

    ImGui::SameLine();
    ImGui::TextUnformatted("Not started");
    ImGui::End();
}

void Debugger::draw_source() {
    ImVec2 area = ImGui::GetMainViewport()->WorkSize;
    ImGui::SetNextWindowPos(ImVec2(10, 80), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(area.x * 0.6f, area.y - 90), ImGuiCond_FirstUseEver);
    // "###Source" keeps the window's id (and saved layout) the same for every file
    ImGui::Begin(("Source: " + path + "###Source").c_str());
    source_view.Render("source");
    ImGui::End();
}
