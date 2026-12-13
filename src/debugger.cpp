#include <string_view>

#include "debugger.h"

const TextEditor::Language* tmlang_language() {
    static const TextEditor::Language language = [] {
        TextEditor::Language tmlang;
        tmlang.name = "tmlang";
        tmlang.singleLineComment = "//";
        tmlang.hasDoubleQuotedStrings = true;
        tmlang.declarations = {"alphabet", "state_set", "transition_func", "tm", "ctm", "ndtm", "tape"};
        tmlang.keywords = {"run", "head", "in", "halt", "halt_yes", "halt_no", "_"};
        tmlang.identifiers = {"R", "L"};
        tmlang.getIdentifier = [](TextEditor::Iterator start, TextEditor::Iterator end) {
            if (start < end && (TextEditor::CodePoint::isXidStart(*start) || *start == '_')) {
                ++start;
                while (start < end && TextEditor::CodePoint::isXidContinue(*start)) ++start;
            }
            return start;
        };
        tmlang.isPunctuation = [](ImWchar codepoint) {
            return codepoint < 128 && std::string_view("(){},.=|&!~#<>-").find(char(codepoint)) != std::string_view::npos;
        };
        return tmlang;
    }();
    return &language;
}

Debugger::Debugger(std::vector<std::unique_ptr<Stmt>> program, std::string source, std::string path)
    : program(std::move(program)), path(std::move(path)) {
    std::erase(source, '\r');
    source_view.SetText(source);
    source_view.SetReadOnlyEnabled(true);
    source_view.SetShowWhitespacesEnabled(false);
    source_view.SetLanguage(tmlang_language());
    source_view.SetLineDecorator(2, [this](TextEditor::Decorator& cell) { draw_breakpoint_cell(cell); });
    collect_breakable_lines();
    reset();
}

// the lines the debugger can stop on: statements, tm transitions and ctm rows
void Debugger::collect_breakable_lines() {
    for (const auto& statement : program) {
        breakable_lines.insert(statement->line());
        if (auto* function = dynamic_cast<const Transition_fun*>(statement.get())) {
            for (const Transition& transition : function->transitions) breakable_lines.insert(transition.state.line);
        }
        else if (auto* ctm = dynamic_cast<const Composite_tm*>(statement.get())) {
            for (const Ctm_row& row : ctm->rows) breakable_lines.insert(row.state.line);
        }
    }
}

// the line of what runs next, a ctm row only counts before its first action
bool Debugger::at_breakpoint() const {
    if (status != DebugStatus::READY || run_outcome) return false;
    int line = 0;
    if (frames.empty()) {
        line = program[statement_index]->line();
    }
    else if (frames.back().tm) {
        if (std::optional<TmStep> next = next_tm_step()) line = next->action.line;
    }
    else if (frames.back().chain_index == 0) {
        line = frames.back().row->line;
    }
    return breakpoints.count(line) > 0;
}

void Debugger::continue_run() {
    do step(); while (status == DebugStatus::READY && !at_breakpoint());
}

void Debugger::reset() {
    env = Environment{};
    status = DebugStatus::READY;
    output.clear();
    leave_run();
    move_to(0, "");
}

void Debugger::step() {
    if (status != DebugStatus::READY) return;
    try {
        if (run_outcome) {
            leave_run();
            move_to(statement_index + 1, "");
        }
        else if (!frames.empty()) {
            if (frames.back().tm) step_tm(frames.back());
            else step_ctm(frames.back());
        }
        else if (auto* run = dynamic_cast<Run*>(program[statement_index].get())) {
            start_run(*run);
        }
        else {
            interpreter.execute(*program[statement_index]);
            move_to(statement_index + 1, "");
        }
    }
    catch (const RuntimeError& error) {
        status = DebugStatus::ERROR;
        error_line = error.tok.line;
        status_text = "Error on line " + std::to_string(error_line) + ": " + error.what();
        add_output(status_text, true);
        update_marker();
    }
}

void Debugger::step_over() {
    size_t depth = frames.size();
    do step(); while (is_run_active() && status == DebugStatus::READY && frames.size() > depth);
}

void Debugger::step_out() {
    size_t depth = frames.size();
    do step(); while (is_run_active() && status == DebugStatus::READY && frames.size() >= depth);
}

void Debugger::finish_run() {
    while (is_run_active() && status == DebugStatus::READY) step();
}

bool Debugger::is_run_active() const {
    return !frames.empty() && !run_outcome;
}

void Debugger::start_run(const Run& run) {
    exec = interpreter.start_run(run);
    current_run = &run;
    push_frame(run.machine.lexeme);
    scroll_tape_to_head = true;
    update_run_status();
    update_marker();
}

void Debugger::push_frame(const std::string& machine) {
    if (auto found_ctm = env.ctms.find(machine); found_ctm != env.ctms.end()) {
        const Ctm& ctm = found_ctm->second;
        frames.push_back({machine, nullptr, "", &ctm, &ctm.rows[0], 0});
    }
    else {
        const TMachine& tm = env.machines.at(machine);
        frames.push_back({machine, &tm, tm.start_state});
    }
}

// same order of checks as Interpreter::run_tm
void Debugger::step_tm(DebugFrame& frame) {
    if (is_halt(frame.state)) {
        return_from_frame(frame.state);
        return;
    }
    if (exec.steps == STEP_LIMIT) {
        end_run({RunStatus::STEP_LIMIT, frame.state});
        return;
    }
    std::optional<TmStep> next = find_tm_step(*frame.tm, frame.state, exec.tape[exec.head]);
    if (!next) {
        end_run({RunStatus::STUCK, frame.state});
        return;
    }
    apply_tm_action(exec, next->action);
    frame.state = next->action.next;
    scroll_tape_to_head = true;

    if (is_halt(frame.state)) {
        return_from_frame(frame.state);
        return;
    }
    if (exec.steps == STEP_LIMIT) {
        end_run({RunStatus::STEP_LIMIT, frame.state});
        return;
    }
    update_run_status();
    update_marker();
}

// one action of the chain, same order of checks as Interpreter::run_ctm
void Debugger::step_ctm(DebugFrame& frame) {
    if (exec.steps == STEP_LIMIT) {
        end_run({RunStatus::STEP_LIMIT, frame.row->label});
        return;
    }
    const CtmAction& action = frame.row->chain[frame.chain_index];
    switch (action.type) {
        case CtmActionType::CALL_TM:
        case CtmActionType::CALL_CTM:
            ++frame.chain_index;          // before the push: push_back can move the frames
            push_frame(action.name);
            break;

        case CtmActionType::HALT:
            return_from_frame(action.name);
            return;

        case CtmActionType::GOTO: {
            apply_ctm_action(exec, action);
            const CtmRow* next_row = interpreter.pick_row(*frame.ctm, action.name, exec);
            if (!next_row) {
                end_run({RunStatus::STUCK, action.name});
                return;
            }
            frame.row = next_row;
            frame.chain_index = 0;
            break;
        }

        default:
            if (!apply_ctm_action(exec, action)) {
                end_run({RunStatus::STUCK, frame.row->label});
                return;
            }
            ++frame.chain_index;
            break;
    }
    scroll_tape_to_head = true;
    update_run_status();
    update_marker();
}

// a halted machine hands control back to its caller, the last one ends the run
void Debugger::return_from_frame(const State& halt_state) {
    if (frames.size() == 1) {
        end_run({RunStatus::HALTED, halt_state});
        return;
    }
    frames.pop_back();
    update_run_status();
    update_marker();
}

void Debugger::end_run(RunOutcome outcome) {
    run_outcome = outcome;
    add_output("run(" + current_run->machine.lexeme + ", " + current_run->tape.lexeme + "): "
        + format_outcome(outcome, exec, exec.steps), false);
    add_output(format_tape(exec), false);
    update_run_status();
    update_marker();
}

void Debugger::add_output(const std::string& text, bool is_error) {
    output.push_back({text, is_error});
    scroll_output_to_bottom = true;
}

void Debugger::leave_run() {
    current_run = nullptr;
    frames.clear();
    run_outcome.reset();
}

std::optional<TmStep> Debugger::next_tm_step() const {
    if (!is_run_active() || !frames.back().tm) return std::nullopt;
    const DebugFrame& frame = frames.back();
    return find_tm_step(*frame.tm, frame.state, exec.tape[exec.head]);
}

std::string Debugger::call_path() const {
    std::string path;
    for (const DebugFrame& frame : frames) {
        if (!path.empty()) path += " > ";
        path += frame.machine;
    }
    return path;
}

void Debugger::move_to(size_t index, const std::string& note) {
    statement_index = index;
    if (statement_index == program.size()) {
        status = DebugStatus::FINISHED;
        status_text = note + "Finished";
    }
    else {
        status_text = note + "Next: line " + std::to_string(program[statement_index]->line());
    }
    update_marker();
}

void Debugger::update_run_status() {
    status_text = "run(" + current_run->machine.lexeme + ", " + current_run->tape.lexeme + "): ";
    if (run_outcome) {
        status_text += format_outcome(*run_outcome, exec, exec.steps);
    }
    else {
        const DebugFrame& frame = frames.back();
        status_text += call_path() + (frame.tm ? " in state " + frame.state : " in row " + frame.row->label)
            + ", " + std::to_string(exec.steps) + " steps";
    }
}

// the editor counts lines from 0, tokens count from 1
void Debugger::update_marker() {
    source_view.ClearMarkers();
    if (status == DebugStatus::ERROR) {
        source_view.AddMarker(error_line - 1, IM_COL32(255, 80, 80, 255), IM_COL32(160, 30, 30, 120), "", status_text);
        source_view.ScrollToLine(error_line - 1);
        return;
    }
    if (status == DebugStatus::FINISHED) return;

    int line = program[statement_index]->line();
    source_view.AddMarker(line - 1, IM_COL32(255, 220, 0, 255), IM_COL32(120, 100, 0, 120), "", "");

    if (is_run_active()) {
        for (size_t i = 0; i + 1 < frames.size(); ++i) {
            source_view.AddMarker(frames[i].row->line - 1, IM_COL32(150, 150, 150, 255), IM_COL32(70, 70, 70, 120),
                "", "calling " + frames[i + 1].machine);
        }
        const DebugFrame& frame = frames.back();
        std::optional<TmStep> next = next_tm_step();
        if (frame.ctm) line = frame.row->line;
        else if (next && next->action.line > 0) line = next->action.line;
        if (line != program[statement_index]->line()) {
            source_view.AddMarker(line - 1, IM_COL32(80, 180, 255, 255), IM_COL32(30, 80, 140, 120), "", "next");
        }
    }
    source_view.ScrollToLine(line - 1);
}
