#pragma once

#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "TextEditor.h"
#include "environment.h"
#include "interpreter.h"
#include "stmt.h"
#include "tm_semantics.h"

enum class DebugStatus { READY, FINISHED, ERROR };

// what the cli would print: run results and runtime errors
struct OutputLine {
    std::string text;
    bool is_error = false;
};

// one independent execution path during a run (single branch for tm/ctm, multiple for ndtm)
struct DebugBranch {
    int id = 1;
    RunExec exec;
    std::vector<ExecFrame> frames;
    std::optional<RunOutcome> outcome;
};

class Debugger {
public:
    Debugger(std::vector<std::unique_ptr<Stmt>> program, std::string source, std::string path);
    int run_gui();

private:
    void step();
    void step_selected_branch();
    void step_over();
    void step_out();
    void finish_run();
    void continue_run();
    bool at_breakpoint() const;
    bool is_branch_at_breakpoint(const DebugBranch& branch) const;
    std::optional<size_t> branch_at_breakpoint() const;
    void collect_breakable_lines();
    void draw_breakpoint_cell(const TextEditor::Decorator& cell);
    bool is_run_active() const;
    bool can_step_selected() const;
    bool all_branches_finished() const;
    size_t active_branch_count() const;
    void start_run(const Run& run);
    void push_frame(DebugBranch& branch, const std::string& machine);
    void step_branch(size_t branch_index);
    void step_tm(size_t branch_index);
    void step_ctm(size_t branch_index);
    void return_from_frame(size_t branch_index, const State& halt_state);
    void end_branch(size_t branch_index, RunOutcome outcome);
    void finish_run_output();
    std::string format_run_summary_text() const;
    void add_output(const std::string& text, bool is_error);
    void leave_run();
    std::optional<TmStep> next_tm_step(const DebugBranch& branch) const;
    std::string call_path(const DebugBranch& branch) const;
    void select_branch(size_t index);
    void reset();
    void move_to(size_t index, const std::string& note);
    void update_run_status();
    void update_marker();

    void draw();
    void draw_controls();
    void draw_source();
    void draw_tape();
    void draw_machine();
    void draw_output();

    std::vector<std::unique_ptr<Stmt>> program;
    std::string path;
    TextEditor source_view;

    Environment env;
    Interpreter interpreter{env};   // keeps a reference to env, so it must come after it
    size_t statement_index = 0;
    DebugStatus status = DebugStatus::READY;
    std::string status_text;
    int error_line = 0;

    const Run* current_run = nullptr;
    std::vector<DebugBranch> branches;
    size_t selected_branch = 0;
    int next_branch_id = 1;
    bool branch_limit_hit = false;
    bool run_finished = false;
    bool scroll_tape_to_head = false;

    std::vector<OutputLine> output;
    bool scroll_output_to_bottom = false;

    std::set<int> breakable_lines;
    std::set<int> breakpoints;
};
