#include "tm_semantics.h"

bool is_halt(const State& state) {
    return state == "halt" || state == "halt_yes" || state == "halt_no";
}

void move_right(RunExec& exec) {
    ++exec.head;
    if (exec.head == exec.tape.size()) exec.tape.push_back("#");
}

void move_left(RunExec& exec) {
    if (exec.tape[exec.head] == "~") move_right(exec);   // built-in L on ~ moves right instead
    else --exec.head;
}

std::optional<TmStep> find_tm_step(const TMachine& tm, const State& state, const Symbol& symbol) {
    auto found = tm.deltas->find({state, symbol});
    if (found != tm.deltas->end()) {
        return TmStep{found->second, false};
    }
    if (symbol == "~") {
        return TmStep{TmAction{state, "~", RIGHT_ARROW}, true};   // default ~ rule
    }
    return std::nullopt;
}

void apply_tm_action(RunExec& exec, const TmAction& action) {
    exec.tape[exec.head] = action.write;
    if (action.action == RIGHT_ARROW) {
        move_right(exec);
    }
    else if (action.action == LEFT_ARROW) {
        --exec.head;
    }
    ++exec.steps;
}

bool apply_ctm_action(RunExec& exec, const CtmAction& action) {
    switch (action.type) {
        case CtmActionType::MOVE_RIGHT:
            move_right(exec);
            break;
        case CtmActionType::MOVE_LEFT:
            move_left(exec);
            break;
        case CtmActionType::WRITE:
            if (exec.tape[exec.head] == "~") return false;   // ~ can never be overwritten
            exec.tape[exec.head] = action.name;
            break;
        case CtmActionType::GOTO:
            break;
        default:
            return true;   // CALL_TM, CALL_CTM, HALT: not handled here, no step
    }
    ++exec.steps;
    return true;
}
