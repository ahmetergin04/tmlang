#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "TextEditor.h"
#include "environment.h"
#include "interpreter.h"
#include "stmt.h"
#include "tm_semantics.h"

enum class DebugStatus { READY, FINISHED, ERROR };

// one running machine: a tm (tm, state) or a ctm (ctm, row, chain_index)
// frames are needed to house machines for the case where a ctm might call other ctms
// so frames are kept in a stack with push and pop like function frames
struct DebugFrame {
    std::string machine;
    const TMachine* tm = nullptr;
    State state;
    const Ctm* ctm = nullptr;
    const CtmRow* row = nullptr;
    size_t chain_index = 0;
};

class Debugger {
public:
    Debugger(std::vector<std::unique_ptr<Stmt>> program, std::string source, std::string path);
    int run_gui();

private:
    void step();
    void step_over();
    void step_out();
    void finish_run();
    void to_next_run();
    bool at_run_statement() const;
    bool is_run_active() const;
    void start_run(const Run& run);
    void push_frame(const std::string& machine);
    void step_tm(DebugFrame& frame);
    void step_ctm(DebugFrame& frame);
    void return_from_frame(const State& halt_state);
    void end_run(RunOutcome outcome);
    void leave_run();
    std::optional<TmStep> next_tm_step() const;
    std::string call_path() const;
    void reset();
    void move_to(size_t index, const std::string& note);
    void update_run_status();
    void update_marker();

    void draw();
    void draw_controls();
    void draw_source();
    void draw_tape();
    void draw_machine();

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
    RunExec exec;
    std::vector<DebugFrame> frames;
    std::optional<RunOutcome> run_outcome;
    bool scroll_tape_to_head = false;
};
