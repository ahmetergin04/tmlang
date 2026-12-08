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
    move_to(0, "");
}

void Debugger::step() {
    if (status != DebugStatus::READY) return;

    Stmt& statement = *program[statement_index];
    std::string note;
    try {
        if (auto* run = dynamic_cast<Run*>(&statement)) {
            note = "Skipped run(" + run->machine.lexeme + ", " + run->tape.lexeme + ") on line "
                + std::to_string(run->line()) + ", running machines comes next.  ";
        }
        else {
            interpreter.execute(statement);
        }
    }
    catch (const RuntimeError& error) {
        status = DebugStatus::ERROR;
        error_line = error.tok.line;
        status_text = "Error on line " + std::to_string(error_line) + ": " + error.what();
        update_marker();
        return;
    }
    move_to(statement_index + 1, note);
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

// the editor counts lines from 0, tokens count from 1
void Debugger::update_marker() {
    source_view.ClearMarkers();
    int line = 0;
    if (status == DebugStatus::ERROR) {
        line = error_line;
        source_view.AddMarker(line - 1, IM_COL32(255, 80, 80, 255), IM_COL32(160, 30, 30, 120), "", status_text);
    }
    else if (status == DebugStatus::READY) {
        line = program[statement_index]->line();
        source_view.AddMarker(line - 1, IM_COL32(255, 220, 0, 255), IM_COL32(120, 100, 0, 120), "", "");
    }
    if (line > 0) source_view.ScrollToLine(line - 1);
}
