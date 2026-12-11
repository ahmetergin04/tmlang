#include "debugger.h"

Debugger::Debugger(std::vector<std::unique_ptr<Stmt>> program, std::string source, std::string path)
    : program(std::move(program)), path(std::move(path)) {
    std::erase(source, '\r');
    source_view.SetText(source);
    source_view.SetReadOnlyEnabled(true);
    source_view.SetShowWhitespacesEnabled(false);
    reset();
}

void Debugger::reset() {
    env = Environment{};
    status = DebugStatus::READY;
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
            step_tm(frames.back());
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
        update_marker();
    }
}

void Debugger::finish_run() {
    while (run_active() && status == DebugStatus::READY) step();
}

void Debugger::to_next_run() {
    do step(); while (status == DebugStatus::READY && frames.empty() && !at_run_statement());
}

bool Debugger::at_run_statement() const {
    return frames.empty() && status == DebugStatus::READY
        && dynamic_cast<const Run*>(program[statement_index].get()) != nullptr;
}

bool Debugger::run_active() const {
    return !frames.empty() && !run_outcome;
}

void Debugger::start_run(const Run& run) {
    if (env.ctms.count(run.machine.lexeme)) {
        move_to(statement_index + 1, "Skipped run(" + run.machine.lexeme + ", " + run.tape.lexeme
            + "): ctm runs come next.  ");
        return;
    }
    exec = interpreter.start_run(run);
    current_run = &run;
    const TMachine& tm = env.machines.at(run.machine.lexeme);
    frames.push_back({run.machine.lexeme, &tm, tm.start_state});
    scroll_tape_to_head = true;
    update_run_status();
    update_marker();
}

void Debugger::step_tm(DebugFrame& frame) {
    std::optional<TmStep> next = find_tm_step(*frame.tm, frame.state, exec.tape[exec.head]);
    if (!next) {
        end_run({RunStatus::STUCK, frame.state});
        return;
    }
    apply_tm_action(exec, next->action);
    frame.state = next->action.next;
    scroll_tape_to_head = true;

    if (is_halt(frame.state)) {
        end_run({RunStatus::HALTED, frame.state});
        return;
    }
    if (exec.steps == STEP_LIMIT) {
        end_run({RunStatus::STEP_LIMIT, frame.state});
        return;
    }
    update_run_status();
    update_marker();
}

void Debugger::end_run(RunOutcome outcome) {
    run_outcome = outcome;
    update_run_status();
    update_marker();
}

void Debugger::leave_run() {
    current_run = nullptr;
    frames.clear();
    run_outcome.reset();
}

std::optional<TmStep> Debugger::next_tm_step() const {
    if (!run_active()) return std::nullopt;
    const DebugFrame& frame = frames.back();
    return find_tm_step(*frame.tm, frame.state, exec.tape[exec.head]);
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
        status_text += "state " + frames.back().state + ", " + std::to_string(exec.steps) + " steps";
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

    std::optional<TmStep> next = next_tm_step();
    if (next && next->action.line > 0) {
        line = next->action.line;
        source_view.AddMarker(line - 1, IM_COL32(80, 180, 255, 255), IM_COL32(30, 80, 140, 120), "", "next transition");
    }
    source_view.ScrollToLine(line - 1);
}
