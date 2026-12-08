#include <iostream>
#include <fstream>
#include <string>
#include <sstream>
#include <optional>

#include "scanner.h"
#include "tm_error.h"
#include "token.h"
#include "parser.h"
#include "ast_printer.h"
#include "environment.h"
#include "interpreter.h"
#include "debugger.h"

Environment global_env;

void run(std::string& source, const InterpreterOptions& options){
    scanner  scanner(source);
	std::vector<token> tokens = scanner.scan_tokens();
    parser parser(tokens);
	std::vector<std::unique_ptr<Stmt>> statements = parser.parse();
    if(had_error) return;
		//   ast_printer printer;
		//   for(const auto& s: statements){
		// std::cout << printer.print(*s) << "\n";
		//   }
	Interpreter interpreter(global_env, options);
	interpreter.interpret(statements);
	// TODO: keep the AST alive for the REPL. CtmRow::condition is a raw expr* into
	// `statements`, which is freed when run() returns, so a CTM declared on one REPL
	// line and run on a later one uses a dangling pointer. Fix: move the statements
	// into a global std::vector<std::unique_ptr<stmt>> program after interpreting.
}

std::optional<std::string> read_source(const std::string& path) {
	std::ifstream input_file(path);
    if (!input_file.is_open()) {
        std::cerr << "Cannot open path: " << path << "\n";
        return std::nullopt;
    }
    std::stringstream ss;
    ss << input_file.rdbuf();
    return ss.str();
}

void run_file(const std::string& path, const InterpreterOptions& options) {
    std::optional<std::string> source = read_source(path);
    if (!source) return;
    run(*source, options);
    if(had_error) exit(65);
	if(had_runtime_error) exit(70);
}

int debug_file(const std::string& path) {
    std::optional<std::string> source = read_source(path);
    if (!source) return 66;
    scanner scanner(*source);
    parser parser(scanner.scan_tokens());
    std::vector<std::unique_ptr<Stmt>> statements = parser.parse();
    if (had_error) return 65;
    return Debugger(std::move(statements), std::move(*source), path).run_gui();
}

void run_prompt(const InterpreterOptions& options) {
    for(;;){
        std::cout << "--> ";
        std::string prompt;
        if(std::getline(std::cin, prompt)){
            run(prompt, options);
        }
        else{break;}

        had_error = false;
        had_runtime_error = false;
    }
}

int main(int argc, char *argv[]) {
    InterpreterOptions options;
    std::string script_path;
    bool debug = false;
    const char* usage = "Usage: tm [-debug] [-printMachineTrace] [-printTransitionTrace] [script]\n";

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "-debug") {
            debug = true;
        }
        else if (arg == "-printMachineTrace") {
            options.print_machine_trace = true;
        }
        else if (arg == "-printTransitionTrace") {
            options.print_transition_trace = true;
        }
        else if (arg[0] != '-' && script_path.empty()) {
            script_path = arg;
        }
        else {
            std::cout << usage;
            return 64;
        }
    }

    if (debug) {
        if (script_path.empty()) {
            std::cout << usage;
            return 64;
        }
        return debug_file(script_path);
    }

    if (!script_path.empty()) { run_file(script_path, options); }
    else { run_prompt(options); }
    return 0;
}
