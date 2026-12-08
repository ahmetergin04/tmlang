#pragma once

#include <memory>
#include <vector>

#include "stmt.h"

class Debugger {
public:
    explicit Debugger(std::vector<std::unique_ptr<Stmt>> program) : program(std::move(program)) {}
    int run_gui();

private:
    void draw();

    std::vector<std::unique_ptr<Stmt>> program;
};
