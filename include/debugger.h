#pragma once

#include <memory>
#include <string>
#include <vector>

#include "TextEditor.h"
#include "stmt.h"

class Debugger {
public:
    Debugger(std::vector<std::unique_ptr<Stmt>> program, std::string source, std::string path);
    int run_gui();

private:
    void draw();
    void draw_controls();
    void draw_source();

    std::vector<std::unique_ptr<Stmt>> program;
    std::string path;
    TextEditor source_view;
};
