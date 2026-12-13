#pragma once

// the rules of running a machine shared by the interpreter and the debugger

#include <optional>
#include <vector>

#include "environment.h"

inline constexpr int STEP_LIMIT = 10000;
inline constexpr size_t MAX_BRANCHES = 1024;

enum class RunStatus { HALTED, STUCK, STEP_LIMIT, BRANCH_LIMIT };

// the working copy of a tape during a run, every machine called in a run shares it within a branch
struct RunExec {
    std::vector<Symbol> tape;
    size_t head = 1;
    int steps = 0;
};

// one active frame on a branch's call stack: either a TM or a CTM/NDTM
struct ExecFrame {
    std::string machine;
    const TMachine* tm = nullptr;
    State state;
    const Ctm* ctm = nullptr;
    const CtmRow* row = nullptr;
    size_t chain_index = 0;
};

struct RunOutcome {
    RunStatus status;
    State stop_state;
};

bool is_halt(const State& state);

// tape head movement (does not count a step)
void move_right(RunExec& exec);   // grows the tape with # when it walks off the end
void move_left(RunExec& exec);    // on ~ it moves right instead

// what a tm does in `state` reading `symbol`
struct TmStep {
    TmAction action;
    bool default_blip_rule;   // true: no transition was given for ~, so the built-in (state, ~, ->) is used
};

// nullopt: no transition applies, the machine is stuck
std::optional<TmStep> find_tm_step(const TMachine& tm, const State& state, const Symbol& symbol);

// writes, moves and counts one step, the caller moves the machine to action.next
void apply_tm_action(RunExec& exec, const TmAction& action);

// runs one MOVE_RIGHT, MOVE_LEFT, WRITE or GOTO and counts one step.
// returns false if the action cannot be done (writing over ~): the machine is stuck.
bool apply_ctm_action(RunExec& exec, const CtmAction& action);
