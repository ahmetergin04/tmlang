#include <algorithm>
#include <iterator>
#include <iostream>

#include "interpreter.h"
#include "ast_printer.h"
#include "tm_error.h"

void Interpreter::interpret(const std::vector<std::unique_ptr<Stmt>>& statements) {
    try {
        for (const auto& s : statements) execute(*s);
    } catch (const RuntimeError& e) {
        runtime_error_report(e.tok.line, " at '" + e.tok.lexeme + "'", e.what());
    }
}

void Interpreter::execute(Stmt& statement) {
    statement.accept(*this);
}

// set could be either state sets or alphabets so the caller will pass in the right map to differantiate
Set Interpreter::eval_set(expr& e, const std::map<std::string, Set>& scope) {
    auto saved = set_scope;
    set_scope = &scope;
    e.accept(*this);
    set_scope = saved;
    return std::move(set_result);
}

// the tape up to the last non-blank cell or the head, whichever is further right, head in [ ]
std::string format_tape(const RunExec& execution) {
    size_t end = execution.tape.size();
    while (end > 0 && execution.tape[end - 1] == "#") --end;
    end = std::max(end, execution.head + 1);
    std::string text;
    for (size_t i = 0; i < end; ++i) {
        const Symbol& cell = execution.tape[i];   // in range: move_right keeps head < tape.size()
        text += (i == execution.head ? "[" + cell + "]" : cell) + ' ';
    }
    return text;
}

// how a run ended, e.g. "halt after 4 steps"; steps is passed in because a call's own step count differs from the run's
std::string format_outcome(const RunOutcome& outcome, const RunExec& execution, int steps) {
    switch (outcome.status) {
        case RunStatus::HALTED:
            return outcome.stop_state + " after " + std::to_string(steps) + " steps";
        case RunStatus::STUCK:
            return "stuck in stop_state " + outcome.stop_state + " reading " + execution.tape[execution.head]
                + " after " + std::to_string(steps) + " steps";
        case RunStatus::STEP_LIMIT:
            return "did not halt within " + std::to_string(STEP_LIMIT) + " steps (stop_state " + outcome.stop_state + ")";
        case RunStatus::BRANCH_LIMIT:
            return "branch limit of " + std::to_string(MAX_BRANCHES) + " reached (stop_state " + outcome.stop_state + ")";
    }
    return "";
}

static std::string machine_kind_label(const ExecFrame& frame) {
    if (frame.tm) return "tm";
    return frame.ctm->is_ndtm ? "ndtm" : "ctm";
}

TraceNode* Interpreter::current_trace_node(Branch& branch) {
    TraceNode* node = &branch.trace.root;
    for (size_t idx : branch.trace.call_indices) {
        node = &node->children[idx];
    }
    return node;
}

void Interpreter::finish_trace_frame(Branch& branch, const ExecFrame& frame, const RunOutcome& outcome) {
    int steps_before = branch.trace.call_steps_before.back();
    TraceNode* node = current_trace_node(branch);
    node->text = frame.machine + " (" + machine_kind_label(frame) + "): "
        + format_outcome(outcome, branch.exec, branch.exec.steps - steps_before)
        + "  |  " + format_tape(branch.exec);
    branch.trace.call_indices.pop_back();
    branch.trace.call_steps_before.pop_back();
}

void Interpreter::record_branch_transition(Branch& branch, const std::string& description) {
    current_trace_node(branch)->children.push_back({description + "  |  " + format_tape(branch.exec), {}});
}

static const BranchSummary* find_best_halt(const std::vector<BranchSummary>& branches, const std::string& halt_name) {
    const BranchSummary* best = nullptr;
    for (const BranchSummary& b : branches) {
        if (b.outcome.status == RunStatus::HALTED && b.outcome.stop_state == halt_name) {
            if (!best || b.steps < best->steps) best = &b;
        }
    }
    return best;
}

std::string format_run_summary(const std::string& machine, const std::string& tape,
                               const std::vector<BranchSummary>& branches, bool branch_limit_hit) {
    const BranchSummary* yes_branch = find_best_halt(branches, "halt_yes");
    const BranchSummary* halt_branch = yes_branch ? nullptr : find_best_halt(branches, "halt");
    bool any_step_limit = false;
    bool any_halt_no = false;
    for (const BranchSummary& b : branches) {
        if (b.outcome.status == RunStatus::STEP_LIMIT) any_step_limit = true;
        if (b.outcome.status == RunStatus::HALTED && b.outcome.stop_state == "halt_no") any_halt_no = true;
    }

    std::string out = "run(" + machine + ", " + tape + "): ";
    if (yes_branch) {
        out += "halt_yes (branch " + std::to_string(yes_branch->id) + " of " + std::to_string(branches.size())
             + ", " + std::to_string(yes_branch->steps) + " steps)";
    } else if (halt_branch) {
        out += "halt (branch " + std::to_string(halt_branch->id) + " of " + std::to_string(branches.size())
             + ", " + std::to_string(halt_branch->steps) + " steps)";
    } else if (branch_limit_hit) {
        out += "branch limit of " + std::to_string(MAX_BRANCHES) + " reached without accepting";
    } else if (any_step_limit) {
        out += "did not halt within " + std::to_string(STEP_LIMIT) + " steps across all branches";
    } else if (any_halt_no) {
        out += "halt_no (all " + std::to_string(branches.size()) + " branches rejected or stuck)";
    } else {
        out += "stuck (all " + std::to_string(branches.size()) + " branches stuck)";
    }
    if (branch_limit_hit && (yes_branch || halt_branch)) {
        out += " [branch limit of " + std::to_string(MAX_BRANCHES) + " reached]";
    }
    return out;
}

void Interpreter::print_run_results(const Run& run, const std::vector<Branch>& branches, bool branch_limit_hit) {
    if (branches.size() == 1 && !branch_limit_hit) {
        const Branch& only = branches.front();
        std::cout << "run(" << run.machine.lexeme << ", " << run.tape.lexeme << "): "
                  << format_outcome(*only.outcome, only.exec, only.exec.steps) << '\n'
                  << format_tape(only.exec) << '\n';
        if (options.tracing() && !only.trace.root.children.empty()) {
            print_trace(only.trace.root.children.front(), "", true);
        }
        return;
    }

    std::vector<BranchSummary> summaries;
    summaries.reserve(branches.size());
    for (const Branch& b : branches) {
        summaries.push_back({b.id, *b.outcome, b.exec.steps});
    }
    std::cout << format_run_summary(run.machine.lexeme, run.tape.lexeme, summaries, branch_limit_hit) << '\n';

    for (const Branch& b : branches) {
        std::cout << "  branch " << b.id << ": "
                  << format_outcome(*b.outcome, b.exec, b.exec.steps) << '\n'
                  << "    " << format_tape(b.exec) << '\n';
    }

    if (options.tracing()) {
        for (const Branch& b : branches) {
            if (b.trace.root.children.empty()) continue;
            std::cout << "  [branch " << b.id << " trace]\n";
            print_trace(b.trace.root.children.front(), "  ", true);
        }
    }
}

// prints one node and its children as an ascii tree
void Interpreter::print_trace(const TraceNode& node, const std::string& prefix, bool is_last) {
    std::cout << prefix << (is_last ? "`-- " : "|-- ") << node.text << '\n';
    std::string child_prefix = prefix + (is_last ? "    " : "|   ");
    for (size_t i = 0; i < node.children.size(); ++i) {
        print_trace(node.children[i], child_prefix, i + 1 == node.children.size());
    }
}

std::string format_move(token_type move) {
    switch (move) {
        case RIGHT_ARROW: return "->";
        case LEFT_ARROW:  return "<-";
        default:          return "<>";
    }
}

// helper to check for alphabet rules
// a (= b
bool subset(const Set& a, const Set& b) {
    return std::includes(b.begin(), b.end(), a.begin(), a.end());
}

void Interpreter::push_frame(Branch& branch, const std::string& name) {
    if (auto found_ctm = env.ctms.find(name); found_ctm != env.ctms.end()) {
        const Ctm& ctm = found_ctm->second;
        branch.frames.push_back({name, nullptr, "", &ctm, &ctm.rows[0], 0});
    } else {
        const TMachine& tm = env.machines.at(name);
        branch.frames.push_back({name, &tm, tm.start_state, nullptr, nullptr, 0});
    }
    if (options.tracing()) {
        TraceNode* parent = current_trace_node(branch);
        branch.trace.call_indices.push_back(parent->children.size());
        branch.trace.call_steps_before.push_back(branch.exec.steps);
        parent->children.emplace_back();
    }
}

void Interpreter::end_branch(Branch& branch, const RunOutcome& outcome) {
    branch.outcome = outcome;
    if (options.tracing()) {
        while (!branch.frames.empty()) {
            finish_trace_frame(branch, branch.frames.back(), outcome);
            branch.frames.pop_back();
        }
    } else {
        branch.frames.clear();
    }
}

void Interpreter::return_from_frame(Branch& branch, const State& halt_state) {
    if (options.tracing()) {
        finish_trace_frame(branch, branch.frames.back(), {RunStatus::HALTED, halt_state});
    }
    branch.frames.pop_back();
    if (branch.frames.empty()) {
        branch.outcome = RunOutcome{RunStatus::HALTED, halt_state};
    }
}

std::vector<const CtmRow*> Interpreter::pick_rows(const Ctm& ctm, const std::string& label, const RunExec& exec) {
    current_head_symbol = exec.tape[exec.head];   // input for the condition visitors
    std::vector<const CtmRow*> matches;

    for (const CtmRow& row : ctm.rows) {
        if (row.label != label) continue;
        row.condition->accept(*this);             // writes condition_result
        if (condition_result) {
            matches.push_back(&row);
            if (!ctm.is_ndtm) break;
        }
    }
    return matches;
}

const CtmRow* Interpreter::pick_row(const Ctm& ctm, const std::string& label, const RunExec& exec) {
    std::vector<const CtmRow*> matches = pick_rows(ctm, label, exec);
    return matches.empty() ? nullptr : matches.front();
}

void Interpreter::step_tm_branch(Branch& branch) {
    ExecFrame& frame = branch.frames.back();
    if (is_halt(frame.state)) {
        return_from_frame(branch, frame.state);
        return;
    }
    if (branch.exec.steps == STEP_LIMIT) {
        end_branch(branch, {RunStatus::STEP_LIMIT, frame.state});
        return;
    }

    Symbol read_symbol = branch.exec.tape[branch.exec.head];
    std::optional<TmStep> step = find_tm_step(*frame.tm, frame.state, read_symbol);
    if (!step) {
        end_branch(branch, {RunStatus::STUCK, frame.state});
        return;
    }

    const TmAction& a = step->action;
    apply_tm_action(branch.exec, a);

    if (options.print_transition_trace) {
        // written like a transition in the language: (state, symbol) |-- (next, write, move)
        record_branch_transition(branch, "(" + frame.state + ", " + read_symbol + ") |-- (" + a.next + ", " + a.write + ", "
            + format_move(a.action) + ")" + (step->default_blip_rule ? "  [default ~ rule]" : ""));
    }
    frame.state = a.next;
    if (is_halt(frame.state)) {
        return_from_frame(branch, frame.state);
    }
}

void Interpreter::step_ctm_branch(Branch& branch, std::deque<Branch>& active, int& next_branch_id, bool& branch_limit_hit) {
    ExecFrame& frame = branch.frames.back();
    if (branch.exec.steps == STEP_LIMIT) {
        end_branch(branch, {RunStatus::STEP_LIMIT, frame.row->label});
        return;
    }

    const CtmAction& action = frame.row->chain[frame.chain_index];
    switch (action.type) {
        case CtmActionType::MOVE_RIGHT:
            apply_ctm_action(branch.exec, action);
            if (options.print_transition_trace) record_branch_transition(branch, "R");
            ++frame.chain_index;
            break;

        case CtmActionType::MOVE_LEFT: {
            bool on_blip = branch.exec.tape[branch.exec.head] == "~";
            apply_ctm_action(branch.exec, action);
            if (options.print_transition_trace) {
                record_branch_transition(branch, on_blip ? "L  [on ~, moved right]" : "L");
            }
            ++frame.chain_index;
            break;
        }

        case CtmActionType::WRITE:
            if (!apply_ctm_action(branch.exec, action)) {
                end_branch(branch, {RunStatus::STUCK, frame.row->label});   // ~ can never be overwritten
                return;
            }
            if (options.print_transition_trace) record_branch_transition(branch, "write " + action.name);
            ++frame.chain_index;
            break;

        case CtmActionType::CALL_TM:
        case CtmActionType::CALL_CTM:
            ++frame.chain_index;   // before push_frame: push_back can reallocate branch.frames
            push_frame(branch, action.name);
            break;

        case CtmActionType::HALT:
            return_from_frame(branch, action.name);
            break;

        case CtmActionType::GOTO: {
            apply_ctm_action(branch.exec, action);   // counts as a step
            const std::string& next_label = action.name;
            std::vector<const CtmRow*> matches = pick_rows(*frame.ctm, next_label, branch.exec);
            if (matches.empty()) {
                if (options.print_transition_trace) {
                    record_branch_transition(branch, "goto " + next_label + ": no row matches");
                }
                end_branch(branch, {RunStatus::STUCK, next_label});
                return;
            }

            // Spawn forked branches for any additional matching rows (NDTM).
            for (size_t i = 1; i < matches.size(); ++i) {
                if (static_cast<size_t>(next_branch_id - 1) >= MAX_BRANCHES) {
                    branch_limit_hit = true;
                    break;
                }
                Branch forked;
                forked.id = next_branch_id++;
                forked.exec = branch.exec;
                forked.frames = branch.frames;
                forked.frames.back().row = matches[i];
                forked.frames.back().chain_index = 0;

                if (options.tracing()) {
                    TraceNode* cursor = &forked.trace.root;
                    for (size_t f = 0; f < forked.frames.size(); ++f) {
                        forked.trace.call_indices.push_back(0);
                        forked.trace.call_steps_before.push_back(branch.trace.call_steps_before[f]);
                        cursor = &cursor->children.emplace_back();
                    }
                    if (options.print_transition_trace) {
                        record_branch_transition(forked, "goto " + next_label + ": row "
                            + ast_printer().print(*matches[i]->condition)
                            + "  [forked from branch " + std::to_string(branch.id) + "]");
                    }
                }
                active.push_back(std::move(forked));
            }

            if (options.print_transition_trace) {
                record_branch_transition(branch, "goto " + next_label + ": row "
                    + ast_printer().print(*matches[0]->condition));
            }
            frame.row = matches[0];
            frame.chain_index = 0;
            break;
        }
    }
}

void Interpreter::step_branch(Branch& branch, std::deque<Branch>& active, int& next_branch_id, bool& branch_limit_hit) {
    if (branch.frames.back().tm) {
        step_tm_branch(branch);
    } else {
        step_ctm_branch(branch, active, next_branch_id, branch_limit_hit);
    }
}

void Interpreter::check_machine_name(const token& name) {
    if (name.lexeme == "R" || name.lexeme == "L")
        throw RuntimeError(name, "'" + name.lexeme + "' is a built-in machine.");
    if (env.machines.count(name.lexeme) || env.ctms.count(name.lexeme))
        throw RuntimeError(name, "'" + name.lexeme + "' is already defined.");
}

// check if a ctm condition is valid
void Interpreter::check_condition_def(expr& condition, const Ctm& ctm) {
    if (auto* logical = dynamic_cast<Logical*>(&condition)) {
        check_condition_def(*logical->left, ctm);
        check_condition_def(*logical->right, ctm);
    }
    else if (auto* equality = dynamic_cast<Equality*>(&condition)) {
        const token& symbol = equality->symbol;
        if (symbol.type == BLANK) return;
        if (ctm.any_alphabet) {
            throw RuntimeError(symbol, "A '_' CTM can only compare the head with '#'.");
        }
        if (!ctm.alphabet.count(symbol.lexeme)) {
            throw RuntimeError(symbol, "Symbol is not in the CTM's alphabet.");
        }
    }
    else if (auto* membership = dynamic_cast<Membership*>(&condition)) {
        if (ctm.any_alphabet) {
            throw RuntimeError(membership->in, "A '_' CTM cannot use 'head in'.");
        }
        if (!subset(eval_set(*membership->set, env.alphabets), ctm.alphabet)) {
            throw RuntimeError(membership->in, "Set is not a subset of the CTM's alphabet.");
        }
    }
    // WildCard: always allowed
}

// the last token of a ctm action chain must be another row of the ctm or halt
// before that it can be write, built in (L or R), a ctm or a tm
CtmAction Interpreter::resolve_action(const token& step, bool is_last, const Set& labels, const Ctm& ctm) {
    switch (step.type) {
        case HALT: case HALT_YES: case HALT_NO: //last step halt
            if (!is_last) {
                throw RuntimeError(step, "A halt state must be the last step of a chain.");
            }
            return {CtmActionType::HALT, step.lexeme};

        case STRING: case BLANK: case BLIP: // write action
            if (step.type != BLANK) {
                if (ctm.any_alphabet) {
                    throw RuntimeError(step, "A '_' CTM can only write '#'.");
                }
                if (!ctm.alphabet.count(step.lexeme)) {
                    throw RuntimeError(step, "Written symbol is not in the CTM's alphabet.");
                }
            }
            return {CtmActionType::WRITE, step.lexeme};

        default:
            break;   // IDENTIFIER: handled below
    }

    const std::string& name = step.lexeme;

    if (labels.count(name)) {
        if (!is_last) {
            throw RuntimeError(step, "A row label must be the last step of a chain.");
        }
        return {CtmActionType::GOTO, name}; // last step another row
    }

    if (name == "R") return {CtmActionType::MOVE_RIGHT, name}; // built-in actions
    if (name == "L") return {CtmActionType::MOVE_LEFT, name};

    if (auto found_tm = env.machines.find(name); found_tm != env.machines.end()) { // call tm
        if (ctm.any_alphabet) {
            throw RuntimeError(step, "A '_' CTM can only call R, L and other '_' CTMs.");
        }
        if (!subset(ctm.alphabet, found_tm->second.alphabet)) {
            throw RuntimeError(step, "The CTM's alphabet is not a subset of the alphabet of '" + name + "'.");
        }
        return {CtmActionType::CALL_TM, name};
    }

    if (auto found_ctm = env.ctms.find(name); found_ctm != env.ctms.end()) { // call ctm
        if (!found_ctm->second.any_alphabet) {
            if (ctm.any_alphabet) {
                throw RuntimeError(step, "A '_' CTM can only call R, L and other '_' CTMs.");
            }
            if (!subset(ctm.alphabet, found_ctm->second.alphabet)) {
                throw RuntimeError(step, "The CTM's alphabet is not a subset of the alphabet of '" + name + "'.");
            }
        }
        return {CtmActionType::CALL_CTM, name};
    }

    throw RuntimeError(step, "Undefined machine or row label '" + name + "'.");
}

void Interpreter::visit(Set_Literal& set) {
    set_result.clear();
    for (const token& t : set.items) set_result.insert(t.lexeme);
}

void Interpreter::visit(Set_Ref& set) {
    auto it = set_scope->find(set.name.lexeme);
    if (it == set_scope->end()) {
        throw RuntimeError(set.name, "Undefined set '" + set.name.lexeme + "'.");
    }
    set_result = it->second;
}

void Interpreter::visit(Set_Binary& set) {
    Set l = eval_set(*set.left,  *set_scope);
    Set r = eval_set(*set.right, *set_scope);
    Set out;
    if (set.op.type == UNION) {
        std::set_union(l.begin(), l.end(), r.begin(), r.end(), std::inserter(out, out.end()));
    }
    else {
        std::set_difference(l.begin(), l.end(), r.begin(), r.end(), std::inserter(out, out.end()));
    }
    set_result = std::move(out);
}

void Interpreter::visit(Alphabet_def& alp_def)  {
    define(env.alphabets,  alp_def.name, eval_set(*alp_def.symbols, env.alphabets));
}

void Interpreter::visit(State_set_def& state_set_def) {
    define(env.state_sets, state_set_def.name, eval_set(*state_set_def.states,  env.state_sets));
}

void Interpreter::visit(Transition_fun& t_func) {
    Set states = eval_set(*t_func.states,   env.state_sets);
    Set alpha  = eval_set(*t_func.alphabet, env.alphabets);
    auto is_symbol = [&](const token& t) {
        return t.type == BLANK || t.type == BLIP || alpha.count(t.lexeme);
    };

    Deltas d;
    for (const Transition& t : t_func.transitions) {
        if (!states.count(t.state.lexeme))
            throw RuntimeError(t.state, "State is not in the state set.");
        if (!is_symbol(t.symbol) || !is_symbol(t.new_symbol))
            throw RuntimeError(t.symbol, "Symbol is not in the alphabet.");
        if (t.new_state.type == STRING && !states.count(t.new_state.lexeme))
            throw RuntimeError(t.new_state, "Next state is not in the state set.");
        if (t.symbol.type == BLIP && (t.new_symbol.type != BLIP || t.direction.type != RIGHT_ARROW))
            throw RuntimeError(t.symbol, "Reading '~' must write '~' and move '->'.");
        if (t.symbol.type != BLIP && t.new_symbol.type == BLIP)
            throw RuntimeError(t.new_symbol, "'~' cannot be written.");

        auto key = std::pair{t.state.lexeme, t.symbol.lexeme};
        if (!d.emplace(key, TmAction{t.new_state.lexeme, t.new_symbol.lexeme, t.direction.type, t.state.line}).second)
            throw RuntimeError(t.state, "Duplicate transition for this (state, symbol).");
    }
    define(env.trans_funcs, t_func.name, std::move(d));
}

void Interpreter::visit(Turing_machine& tm) {
    check_machine_name(tm.name);
    Set states = eval_set(*tm.states,   env.state_sets);
    Set alpha  = eval_set(*tm.alphabet, env.alphabets);
    if (!states.count(tm.start.lexeme)) {
        throw RuntimeError(tm.start, "Start state is not in the state set.");
    }

    auto f = env.trans_funcs.find(tm.func.lexeme);
    if (f == env.trans_funcs.end()) {
        throw RuntimeError(tm.func, "Undefined transition function '" + tm.func.lexeme + "'.");
    }

    bool deciding = tm.final_state.state.size() == 2;   // {halt_yes, halt_no}
    for (const auto& [key, act] : f->second) { //loop through the deltas of the machine
        bool bad = false;
        if (deciding) {
            bad = act.next == "halt";
        } else {
            bad = (act.next == "halt_yes" || act.next == "halt_no");
        }
        if (bad) throw RuntimeError(tm.func, "Transition enters '" + act.next + "', which this machine does not declare.");
    }
    define(env.machines, tm.name, TMachine{std::move(states), std::move(alpha), tm.start.lexeme, &f->second, deciding});
}

void Interpreter::visit(Tape_def& tape_def) {
    Set alpha = eval_set(*tape_def.alphabet, env.alphabets);
    std::vector<Symbol> cells;
    for (const token& c : tape_def.cells) {
        if (c.type == STRING && !alpha.count(c.lexeme)) {
            throw RuntimeError(c, "Tape symbol is not in the alphabet.");
        }
        cells.push_back(c.lexeme);
    }
    define(env.tapes, tape_def.name, Tape{std::move(alpha), std::move(cells)});
}

RunExec Interpreter::start_run(const Run& run) {
    auto t = env.tapes.find(run.tape.lexeme);
    if (t == env.tapes.end()) {
        throw RuntimeError(run.tape, "Undefined tape '" + run.tape.lexeme + "'.");
    }
    const Tape& tape = t->second;

    RunExec exec {tape.cells};   // a copy: the declared tape can be reused

    if (auto found_tm = env.machines.find(run.machine.lexeme); found_tm != env.machines.end()) {
        if (!subset(tape.alphabet, found_tm->second.alphabet)) {
            throw RuntimeError(run.tape, "The tape's alphabet is not a subset of the alphabet of '" + run.machine.lexeme + "'.");
        }
    }
    else if (auto found_ctm = env.ctms.find(run.machine.lexeme); found_ctm != env.ctms.end()) {
        const Ctm& ctm = found_ctm->second;
        if (!ctm.any_alphabet && !subset(tape.alphabet, ctm.alphabet)) {
            throw RuntimeError(run.tape, "The tape's alphabet is not a subset of the alphabet of '" + run.machine.lexeme + "'.");
        }
    }
    else {
        throw RuntimeError(run.machine, "Undefined machine '" + run.machine.lexeme + "'.");
    }
    return exec;
}

void Interpreter::visit(Run& run) {
    RunExec initial_exec = start_run(run);

    std::deque<Branch> active;
    std::vector<Branch> finished;
    int next_branch_id = 1;
    bool branch_limit_hit = false;

    Branch initial;
    initial.id = next_branch_id++;
    initial.exec = std::move(initial_exec);
    push_frame(initial, run.machine.lexeme);
    active.push_back(std::move(initial));

    while (!active.empty()) {
        Branch branch = std::move(active.front());
        active.pop_front();

        step_branch(branch, active, next_branch_id, branch_limit_hit);

        if (branch.outcome) {
            finished.push_back(std::move(branch));
        } else {
            active.push_back(std::move(branch));
        }
    }

    std::sort(finished.begin(), finished.end(), [](const Branch& a, const Branch& b) {
        return a.id < b.id;
    });
    print_run_results(run, finished, branch_limit_hit);
}

// defining a ctm or ndtm in the environment
void Interpreter::visit(Composite_tm& ctm_def) {
    check_machine_name(ctm_def.name);

    Ctm ctm;
    ctm.is_ndtm = ctm_def.is_ndtm;
    ctm.any_alphabet = ctm_def.alphabet == nullptr;
    if (!ctm.any_alphabet) {
        ctm.alphabet = eval_set(*ctm_def.alphabet, env.alphabets);
    }

    Set labels;
    for (const Ctm_row& ast_row : ctm_def.rows) {
        if (ast_row.state.type != IDENTIFIER) continue; // the > row
        const std::string& label = ast_row.state.lexeme;
        if (label == "R" || label == "L" || env.machines.count(label) || env.ctms.count(label)) {
            throw RuntimeError(ast_row.state, "Row label '" + label + "' has the same name as a machine.");
        }
        labels.insert(label);
    }

    for (Ctm_row& ast_row : ctm_def.rows) {
        check_condition_def(*ast_row.condition, ctm);

        CtmRow row{ast_row.state.lexeme, ast_row.condition.get(), {}, ast_row.state.line};
        for (size_t i = 0; i < ast_row.next_tm.size(); ++i) {
            bool is_last = (i + 1 == ast_row.next_tm.size());
            row.chain.push_back(resolve_action(ast_row.next_tm[i], is_last, labels, ctm));
        }

        CtmActionType end_type = row.chain.back().type;
        if (end_type != CtmActionType::HALT && end_type != CtmActionType::GOTO) {
            throw RuntimeError(ast_row.next_tm.back(), "A chain must end with a halt state or a row label.");
        }
        ctm.rows.push_back(std::move(row));
    }

    define(env.ctms, ctm_def.name, std::move(ctm));
}

// _ in the > row: always true
void Interpreter::visit(WildCard& wildcard) {
    condition_result = true;
}

void Interpreter::visit(Equality& equality) {
    bool head_matches = (current_head_symbol == equality.symbol.lexeme);
    bool is_equal_op  = (equality.op.type == EQUAL_EQUAL);
    condition_result  = (head_matches == is_equal_op);
}

void Interpreter::visit(Membership& membership) {
    Set symbols = eval_set(*membership.set, env.alphabets);
    condition_result = symbols.count(current_head_symbol) > 0;
}

void Interpreter::visit(Logical& logical) {
    logical.left->accept(*this);
    bool left_result = condition_result;

    if (logical.op.type == OR ? left_result : !left_result) return;

    logical.right->accept(*this);
}
