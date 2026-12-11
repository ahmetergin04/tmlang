#include <algorithm>
#include <iostream>

#include <GLFW/glfw3.h>
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include "ast_printer.h"
#include "debugger.h"

// a button on the controls line, its tooltip also shows while it is disabled
static bool control_button(const char* label, bool enabled, const char* tooltip) {
    ImGui::BeginDisabled(!enabled);
    bool clicked = ImGui::Button(label);
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("%s", tooltip);
    ImGui::SameLine();
    return clicked;
}

// (label, condition, chain) with the next action in brackets
static std::string format_row(const CtmRow& row, size_t next_action) {
    std::string chain;
    for (size_t i = 0; i < row.chain.size(); ++i) {
        if (i > 0) chain += ".";
        chain += i == next_action ? "[" + row.chain[i].name + "]" : row.chain[i].name;
    }
    return "(" + row.label + ", " + ast_printer().print(*row.condition) + ", " + chain + ")";
}

int Debugger::run_gui() {
    if (!glfwInit()) {
        std::cerr << "Cannot start the debugger: GLFW could not be initialized.\n";
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);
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
    float dpi_scale = 1.0f;
    glfwGetWindowContentScale(window, &dpi_scale, nullptr);
    ImGuiStyle& style = ImGui::GetStyle();
    style.ScaleAllSizes(dpi_scale);
    style.FontScaleDpi = dpi_scale;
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
    const ImGuiStyle& style = ImGui::GetStyle();
    float controls_height = 2 * ImGui::GetFrameHeight() + 2 * style.WindowPadding.y;
    float tape_height = 2 * ImGui::GetFrameHeight() + style.ScrollbarSize + 2 * style.WindowPadding.y + style.ItemSpacing.y;
    float source_width = area.x * 0.6f;
    float side_x = origin.x + source_width;
    float side_width = area.x - source_width;
    float body_y = origin.y + controls_height;

    place_panel(origin, ImVec2(area.x, controls_height));
    draw_controls();

    place_panel(ImVec2(origin.x, body_y), ImVec2(source_width, area.y - controls_height));
    draw_source();

    place_panel(ImVec2(side_x, body_y), ImVec2(side_width, tape_height));
    draw_tape();

    float lower_height = area.y - controls_height - tape_height;
    float machine_height = lower_height * 0.5f;
    place_panel(ImVec2(side_x, body_y + tape_height), ImVec2(side_width, machine_height));
    draw_machine();

    place_panel(ImVec2(side_x, body_y + tape_height + machine_height), ImVec2(side_width, lower_height - machine_height));
    draw_output();
}

void Debugger::draw_controls() {
    ImGui::Begin("Controls", nullptr, panel_flags);

    bool ready = status == DebugStatus::READY;
    if (control_button("Step", ready,
            "Run one statement, or one action of the running machine.\nA call goes into the called machine.")) {
        step();
    }
    if (control_button("Step over", is_run_active(),
            "Like Step, but a call runs the whole called machine\nand stops at the caller's next action.")) {
        step_over();
    }
    if (control_button("Step out", is_run_active() && frames.size() > 1,
            "Run the current machine until it halts\nand stops back in the CTM that called it.")) {
        step_out();
    }
    if (control_button("Finish run", is_run_active(),
            "Run the current run to its end, ignoring breakpoints:\nhalt, stuck or the step limit.")) {
        finish_run();
    }
    if (control_button("Continue", ready,
            "Run until a breakpoint, an error or the end of the program.\nClick next to a line number to set a breakpoint.")) {
        continue_run();
    }
    if (control_button("Reset", true, "Start the program over from the first statement.")) {
        reset();
    }
    ImGui::TextUnformatted(status_text.c_str());
    ImGui::End();
}

void Debugger::draw_source() {
    ImGui::Begin(("Source: " + path).c_str(), nullptr, panel_flags);
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.25f);
    source_view.Render("source");
    ImGui::PopFont();
    ImGui::End();
}

void Debugger::draw_output() {
    ImGui::Begin("Output", nullptr, panel_flags | ImGuiWindowFlags_HorizontalScrollbar);
    if (output.empty()) ImGui::TextDisabled("Run results and errors appear here");
    for (const OutputLine& line : output) {
        if (line.is_error) ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 110, 110, 255));
        ImGui::TextUnformatted(line.text.c_str());
        if (line.is_error) ImGui::PopStyleColor();
    }
    if (scroll_output_to_bottom) {
        ImGui::SetScrollHereY(1.0f);
        scroll_output_to_bottom = false;
    }
    ImGui::End();
}

// called by the source view for every visible line, the editor counts lines from 0
void Debugger::draw_breakpoint_cell(const TextEditor::Decorator& cell) {
    int line = static_cast<int>(cell.line) + 1;
    if (!breakable_lines.count(line)) return;

    ImVec2 corner = ImGui::GetCursorScreenPos();
    if (ImGui::InvisibleButton("breakpoint", ImVec2(cell.width, cell.height))) {
        if (!breakpoints.erase(line)) breakpoints.insert(line);
    }
    ImVec2 center(corner.x + cell.width * 0.5f, corner.y + cell.height * 0.5f);
    float radius = cell.height * 0.3f;
    ImDrawList* draw_list = ImGui::GetWindowDrawList();
    if (breakpoints.count(line)) draw_list->AddCircleFilled(center, radius, IM_COL32(230, 60, 60, 255));
    else if (ImGui::IsItemHovered()) draw_list->AddCircleFilled(center, radius, IM_COL32(230, 60, 60, 90));
}

void Debugger::draw_tape() {
    ImGui::Begin("Tape", nullptr, panel_flags | ImGuiWindowFlags_HorizontalScrollbar);
    if (!current_run) {
        ImGui::TextDisabled("No run active");
        ImGui::End();
        return;
    }

    float cell_width = 0;
    for (const Symbol& symbol : exec.tape) {
        cell_width = std::max(cell_width, ImGui::CalcTextSize(symbol.c_str()).x);
    }
    cell_width += 2 * ImGui::GetStyle().FramePadding.x;

    ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0.5f, 0.5f));
    for (size_t i = 0; i < exec.tape.size(); ++i) {
        if (i > 0) ImGui::SameLine();
        ImGui::PushID(static_cast<int>(i));
        ImGui::Selectable(exec.tape[i].c_str(), i == exec.head, ImGuiSelectableFlags_None, ImVec2(cell_width, 0));
        if (i == exec.head && scroll_tape_to_head) {
            ImGui::SetScrollHereX(0.5f);
            scroll_tape_to_head = false;
        }
        ImGui::PopID();
    }
    ImGui::PopStyleVar();
    ImGui::End();
}

void Debugger::draw_machine() {
    ImGui::Begin("Machine", nullptr, panel_flags);
    if (frames.empty()) {
        ImGui::TextDisabled("No run active");
        ImGui::End();
        return;
    }

    for (size_t i = 0; i < frames.size(); ++i) {
        const DebugFrame& stack_frame = frames[i];
        std::string where = stack_frame.tm ? "state " + stack_frame.state : "row " + stack_frame.row->label;
        std::string line = std::string(i * 2, ' ') + stack_frame.machine + (stack_frame.tm ? " (tm)  " : " (ctm)  ") + where;
        if (i + 1 == frames.size()) ImGui::TextUnformatted(line.c_str());
        else ImGui::TextDisabled("%s", line.c_str());
    }
    ImGui::Separator();

    const DebugFrame& frame = frames.back();
    const Symbol& reading = exec.tape[exec.head];
    ImGui::Text("steps:   %d", exec.steps);
    ImGui::Text("head:    cell %zu, reading %s", exec.head, reading.c_str());

    if (frame.ctm) {
        ImGui::Text("row:     %s", format_row(*frame.row, frame.chain_index).c_str());
    }
    if (run_outcome) {
        ImGui::Text("result:  %s", format_outcome(*run_outcome, exec, exec.steps).c_str());
    }
    else if (frame.ctm) {
        ImGui::Text("next:    %s", frame.row->chain[frame.chain_index].name.c_str());
    }
    else if (std::optional<TmStep> next = next_tm_step()) {
        const TmAction& action = next->action;
        ImGui::Text("next:    (%s, %s) |-- (%s, %s, %s)%s", frame.state.c_str(), reading.c_str(),
            action.next.c_str(), action.write.c_str(), format_move(action.action).c_str(),
            next->default_blip_rule ? "  [default ~ rule]" : "");
    }
    else {
        ImGui::Text("next:    none, the machine is stuck");
    }
    ImGui::End();
}
