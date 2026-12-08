#pragma once

#include <memory>
#include <string>
#include <vector>

#include "TextEditor.h"
#include "environment.h"
#include "interpreter.h"
#include "stmt.h"

enum class DebugStatus { READY, FINISHED, ERROR };

class Debugger {
public:
    Debugger(std::vector<std::unique_ptr<Stmt>> program, std::string source, std::string path);
    int run_gui();

private:
    void step();
    void reset();
    void move_to(size_t index, const std::string& note);
    void update_marker();

    void draw();
    void draw_controls();
    void draw_source();

    std::vector<std::unique_ptr<Stmt>> program;
    std::string path;
    TextEditor source_view;

    Environment env;
    Interpreter interpreter{env};   // keeps a reference to env, so it must come after it
    size_t statement_index = 0;
    DebugStatus status = DebugStatus::READY;
    std::string status_text;
    int error_line = 0;
};
