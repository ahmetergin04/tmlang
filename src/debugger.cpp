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

// the line of what runs next, a ctm/ndtm row only counts before its first action
bool Debugger::is_branch_at_breakpoint(const DebugBranch& branch) const {
    if (branch.outcome || branch.frames.empty()) return false;
    int line = 0;
    const ExecFrame& top = branch.frames.back();
    if (top.tm) {
        if (std::optional<TmStep> next = next_tm_step(branch)) line = next->action.line;
    }
    else if (top.chain_index == 0) {
        line = top.row->line;
    }
    return breakpoints.count(line) > 0;
}

std::optional<size_t> Debugger::branch_at_breakpoint() const {
    if (status != DebugStatus::READY || !is_run_active()) return std::nullopt;
    if (selected_branch < branches.size() && is_branch_at_breakpoint(branches[selected_branch])) {
        return selected_branch;
    }
    for (size_t i = 0; i < branches.size(); ++i) {
        if (is_branch_at_breakpoint(branches[i])) return i;
    }
    return std::nullopt;
}

bool Debugger::at_breakpoint() const {
    if (status != DebugStatus::READY || run_finished) return false;
    if (!is_run_active()) {
        return statement_index < program.size() && breakpoints.count(program[statement_index]->line()) > 0;
    }
    return branch_at_breakpoint().has_value();
}

void Debugger::continue_run() {
    do {
        step();
        if (auto hit = branch_at_breakpoint()) {
            if (selected_branch != *hit) {
                select_branch(*hit);
            }
            break;
        }
    } while (status == DebugStatus::READY && (is_run_active() || !at_breakpoint()));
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
        if (run_finished) {
            leave_run();
            move_to(statement_index + 1, "");
        }
        else if (is_run_active()) {
            // Snapshot initial branch count so newly forked branches begin on the next step (BFS wave).
            size_t count = branches.size();
            for (size_t i = 0; i < count; ++i) {
                if (!branches[i].outcome) step_branch(i);
            }
            scroll_tape_to_head = true;
            if (all_branches_finished()) {
                finish_run_output();
            }
            else {
                update_run_status();
                update_marker();
            }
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

void Debugger::step_selected_branch() {
    if (status != DebugStatus::READY || !can_step_selected()) return;
    step_branch(selected_branch);
    scroll_tape_to_head = true;
    if (all_branches_finished()) {
        finish_run_output();
    }
    else {
        update_run_status();
        update_marker();
    }
}

void Debugger::step_over() {
    if (!can_step_selected()) {
        if (is_run_active()) step();
        return;
    }
    size_t depth = branches[selected_branch].frames.size();
    do {
        step_selected_branch();
    } while (is_run_active() && status == DebugStatus::READY && can_step_selected()
             && branches[selected_branch].frames.size() > depth);
}

void Debugger::step_out() {
    if (!can_step_selected()) return;
    size_t depth = branches[selected_branch].frames.size();
    do {
        step_selected_branch();
    } while (is_run_active() && status == DebugStatus::READY && can_step_selected()
             && branches[selected_branch].frames.size() >= depth);
}

void Debugger::finish_run() {
    while (is_run_active() && status == DebugStatus::READY) step();
}

bool Debugger::is_run_active() const {
    return current_run != nullptr && !run_finished;
}

bool Debugger::can_step_selected() const {
    return is_run_active() && selected_branch < branches.size() && !branches[selected_branch].outcome;
}

bool Debugger::all_branches_finished() const {
    for (const DebugBranch& b : branches) {
        if (!b.outcome) return false;
    }
    return !branches.empty();
}

size_t Debugger::active_branch_count() const {
    size_t active = 0;
    for (const DebugBranch& b : branches) {
        if (!b.outcome) ++active;
    }
    return active;
}

void Debugger::start_run(const Run& run) {
    RunExec initial_exec = interpreter.start_run(run);
    current_run = &run;
    branches.clear();
    selected_branch = 0;
    next_branch_id = 1;
    branch_limit_hit = false;
    run_finished = false;

    DebugBranch initial;
    initial.id = next_branch_id++;
    initial.exec = std::move(initial_exec);
    push_frame(initial, run.machine.lexeme);
    branches.push_back(std::move(initial));

    scroll_tape_to_head = true;
    update_run_status();
    update_marker();
}

void Debugger::push_frame(DebugBranch& branch, const std::string& machine) {
    if (auto found_ctm = env.ctms.find(machine); found_ctm != env.ctms.end()) {
        const Ctm& ctm = found_ctm->second;
        branch.frames.push_back({machine, nullptr, "", &ctm, &ctm.rows[0], 0});
    }
    else {
        const TMachine& tm = env.machines.at(machine);
        branch.frames.push_back({machine, &tm, tm.start_state, nullptr, nullptr, 0});
    }
}

void Debugger::step_branch(size_t branch_index) {
    if (branches[branch_index].frames.back().tm) {
        step_tm(branch_index);
    }
    else {
        step_ctm(branch_index);
    }
}

// same order of checks as Interpreter::step_tm_branch
void Debugger::step_tm(size_t branch_index) {
    DebugBranch& branch = branches[branch_index];
    ExecFrame& frame = branch.frames.back();
    if (is_halt(frame.state)) {
        return_from_frame(branch_index, frame.state);
        return;
    }
    if (branch.exec.steps == STEP_LIMIT) {
        end_branch(branch_index, {RunStatus::STEP_LIMIT, frame.state});
        return;
    }
    std::optional<TmStep> next = find_tm_step(*frame.tm, frame.state, branch.exec.tape[branch.exec.head]);
    if (!next) {
        end_branch(branch_index, {RunStatus::STUCK, frame.state});
        return;
    }
    apply_tm_action(branch.exec, next->action);
    frame.state = next->action.next;

    if (is_halt(frame.state)) {
        return_from_frame(branch_index, frame.state);
        return;
    }
    if (branch.exec.steps == STEP_LIMIT) {
        end_branch(branch_index, {RunStatus::STEP_LIMIT, frame.state});
        return;
    }
}

// one action of the chain, same order of checks as Interpreter::step_ctm_branch
void Debugger::step_ctm(size_t branch_index) {
    DebugBranch& branch = branches[branch_index];
    ExecFrame& frame = branch.frames.back();
    if (branch.exec.steps == STEP_LIMIT) {
        end_branch(branch_index, {RunStatus::STEP_LIMIT, frame.row->label});
        return;
    }
    const CtmAction& action = frame.row->chain[frame.chain_index];
    switch (action.type) {
        case CtmActionType::CALL_TM:
        case CtmActionType::CALL_CTM:
            ++frame.chain_index;          // before push_back: push_back can reallocate branch.frames
            push_frame(branch, action.name);
            break;

        case CtmActionType::HALT:
            return_from_frame(branch_index, action.name);
            return;

        case CtmActionType::GOTO: {
            apply_ctm_action(branch.exec, action);
            std::vector<const CtmRow*> matches = interpreter.pick_rows(*frame.ctm, action.name, branch.exec);
            if (matches.empty()) {
                end_branch(branch_index, {RunStatus::STUCK, action.name});
                return;
            }
            for (size_t i = 1; i < matches.size(); ++i) {
                if (branches.size() >= MAX_BRANCHES) {
                    branch_limit_hit = true;
                    break;
                }
                // Copy before mutating branches[branch_index]; push_back may reallocate branches.
                DebugBranch forked;
                forked.id = next_branch_id++;
                forked.exec = branches[branch_index].exec;
                forked.frames = branches[branch_index].frames;
                forked.frames.back().row = matches[i];
                forked.frames.back().chain_index = 0;
                branches.push_back(std::move(forked));
            }
            branches[branch_index].frames.back().row = matches[0];
            branches[branch_index].frames.back().chain_index = 0;
            break;
        }

        default:
            if (!apply_ctm_action(branch.exec, action)) {
                end_branch(branch_index, {RunStatus::STUCK, frame.row->label});
                return;
            }
            ++frame.chain_index;
            break;
    }
}

// a halted machine hands control back to its caller, the last one ends the branch
void Debugger::return_from_frame(size_t branch_index, const State& halt_state) {
    DebugBranch& branch = branches[branch_index];
    if (branch.frames.size() == 1) {
        end_branch(branch_index, {RunStatus::HALTED, halt_state});
        return;
    }
    branch.frames.pop_back();
}

void Debugger::end_branch(size_t branch_index, RunOutcome outcome) {
    branches[branch_index].outcome = outcome;
}

std::string Debugger::format_run_summary_text() const {
    if (branches.size() == 1 && !branch_limit_hit) {
        const DebugBranch& only = branches.front();
        return "run(" + current_run->machine.lexeme + ", " + current_run->tape.lexeme + "): "
            + format_outcome(*only.outcome, only.exec, only.exec.steps);
    }
    std::vector<BranchSummary> summaries;
    summaries.reserve(branches.size());
    for (const DebugBranch& b : branches) {
        summaries.push_back({b.id, *b.outcome, b.exec.steps});
    }
    return format_run_summary(current_run->machine.lexeme, current_run->tape.lexeme, summaries, branch_limit_hit);
}

void Debugger::finish_run_output() {
    run_finished = true;
    add_output(format_run_summary_text(), false);
    if (branches.size() == 1 && !branch_limit_hit) {
        add_output(format_tape(branches.front().exec), false);
    }
    else {
        for (const DebugBranch& b : branches) {
            add_output("  branch " + std::to_string(b.id) + ": "
                + format_outcome(*b.outcome, b.exec, b.exec.steps), false);
            add_output("    " + format_tape(b.exec), false);
        }
    }
    update_run_status();
    update_marker();
}

void Debugger::add_output(const std::string& text, bool is_error) {
    output.push_back({text, is_error});
    scroll_output_to_bottom = true;
}

void Debugger::leave_run() {
    current_run = nullptr;
    branches.clear();
    selected_branch = 0;
    next_branch_id = 1;
    branch_limit_hit = false;
    run_finished = false;
}

std::optional<TmStep> Debugger::next_tm_step(const DebugBranch& branch) const {
    if (branch.outcome || branch.frames.empty() || !branch.frames.back().tm) return std::nullopt;
    const ExecFrame& frame = branch.frames.back();
    return find_tm_step(*frame.tm, frame.state, branch.exec.tape[branch.exec.head]);
}

std::string Debugger::call_path(const DebugBranch& branch) const {
    std::string path;
    for (const ExecFrame& frame : branch.frames) {
        if (!path.empty()) path += " > ";
        path += frame.machine;
    }
    return path;
}

void Debugger::select_branch(size_t index) {
    if (index >= branches.size()) return;
    selected_branch = index;
    scroll_tape_to_head = true;
    update_run_status();
    update_marker();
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
    if (run_finished) {
        status_text = format_run_summary_text();
        return;
    }
    status_text = "run(" + current_run->machine.lexeme + ", " + current_run->tape.lexeme + "): ";
    const DebugBranch& branch = branches[selected_branch];
    if (branches.size() > 1) {
        status_text += "[branch " + std::to_string(branch.id) + "/" + std::to_string(branches.size())
            + ", " + std::to_string(active_branch_count()) + " active] ";
    }
    if (branch.outcome) {
        status_text += format_outcome(*branch.outcome, branch.exec, branch.exec.steps);
    }
    else {
        const ExecFrame& frame = branch.frames.back();
        status_text += call_path(branch) + (frame.tm ? " in state " + frame.state : " in row " + frame.row->label)
            + ", " + std::to_string(branch.exec.steps) + " steps";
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

    if (is_run_active() && selected_branch < branches.size()) {
        const DebugBranch& branch = branches[selected_branch];
        if (!branch.outcome && !branch.frames.empty()) {
            for (size_t i = 0; i + 1 < branch.frames.size(); ++i) {
                source_view.AddMarker(branch.frames[i].row->line - 1, IM_COL32(150, 150, 150, 255), IM_COL32(70, 70, 70, 120),
                    "", "calling " + branch.frames[i + 1].machine);
            }
            const ExecFrame& frame = branch.frames.back();
            std::optional<TmStep> next = next_tm_step(branch);
            if (frame.ctm) line = frame.row->line;
            else if (next && next->action.line > 0) line = next->action.line;
            if (line != program[statement_index]->line()) {
                source_view.AddMarker(line - 1, IM_COL32(80, 180, 255, 255), IM_COL32(30, 80, 140, 120), "", "next");
            }
        }
    }
    source_view.ScrollToLine(line - 1);
}
