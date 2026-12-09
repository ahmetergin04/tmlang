#pragma once

#include <stdexcept>

#include "stmt.h"
#include "visitor.h"
#include "environment.h"
#include "tm_semantics.h"

using std::unique_ptr;

struct RuntimeError : std::runtime_error {
    token tok;
    RuntimeError(const token& t, const std::string& msg) : std::runtime_error(msg), tok(t) {}
};

// command line flags that change what the interpreter prints
struct InterpreterOptions {
    bool print_machine_trace = false;      // -printMachineTrace
    bool print_transition_trace = false;   // -printTransitionTrace (also records the calls, as the tree's inner nodes)
    bool tracing() const { return print_machine_trace || print_transition_trace; }
};

// a machine call or (with -printTransitionTrace) a single transition in the trace tree;
// only calls have children: the calls and transitions made inside them
struct TraceNode {
    std::string text;                  // the printed line; for a call, filled in when it returns
    std::vector<TraceNode> children;
};

// helpers for printing by the interpreter
std::string format_tape(const RunExec& execution);
std::string format_outcome(const RunOutcome& outcome, const RunExec& execution, int steps);
std::string format_move(token_type move);

class Interpreter : public Visitor {
public:
	Interpreter(Environment& env, InterpreterOptions options = {}) : env(env), options(options) {}
	void interpret(const std::vector<std::unique_ptr<Stmt>>& statements);
	void execute(Stmt& statement);
	RunExec start_run(const Run& run);
    const CtmRow* pick_row(const Ctm& ctm, const std::string& label, const RunExec& exec);

private:
	void visit(Set_Literal& expr) override;
	void visit(Set_Ref& expr) override;
	void visit(Set_Binary& expr) override;
	void visit(WildCard& expr) override;
	void visit(Logical& expr) override;
	void visit(Membership& expr) override;
	void visit(Equality& expr) override;

	void visit(Alphabet_def& stmt) override;
	void visit(State_set_def& stmt) override;
	void visit(Transition_fun& stmt) override;
	void visit(Turing_machine& stmt) override;
	void visit(Tape_def& stmt) override;
	void visit(Composite_tm& stmt) override;
	void visit(Run& stmt) override;
	 
	Environment& env;
	InterpreterOptions options;

	// the node that calls made right now attach under (only used while tracing)
	TraceNode* current_trace = nullptr;

	Set set_result; // helper member for the 3 different declaration methods of a set (state or alphabet)
	const std::map<std::string, Set>* set_scope = nullptr;

    // ctm conditions: current_head_symbol goes in, condition_result comes out
    Symbol current_head_symbol;
    bool condition_result = false;

    RunOutcome run_tm(const TMachine& tm, RunExec& exec);
    RunOutcome run_ctm(const Ctm& ctm, RunExec& exec);
    RunOutcome call_machine(const std::string& name, RunExec& exec); // runs a tm or ctm by name, recording it in the trace

	void print_result(const Run& s, const RunOutcome& o, const RunExec& x);
	void print_trace(const TraceNode& node, const std::string& prefix, bool is_last);
	void record_transition(const std::string& description, const RunExec& exec); // adds a leaf under the current call

    // helpers
	Set eval_set(expr& e, const std::map<std::string, Set>& scope);
	void check_machine_name(const token& name);
    void check_condition_def(expr& condition, const Ctm& ctm); //ctm conditions to be evaluated
    CtmAction resolve_action(const token& step, bool is_last, const Set& labels, const Ctm& ctm); //turns one chain item of a ctm in to a CtmAction object
};

//templated func to define things in the environment maps of the interpreter
template <typename T>
void define(std::map<std::string, T>& m, const token& name, T value) {
    if (!m.emplace(name.lexeme, std::move(value)).second) {
        throw RuntimeError(name, "'" + name.lexeme + "' is already defined.");
	}
}
