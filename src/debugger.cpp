#include "debugger.h"

Debugger::Debugger(std::vector<std::unique_ptr<Stmt>> program, std::string source, std::string path)
    : program(std::move(program)), path(std::move(path)) {
    std::erase(source, '\r');
    source_view.SetText(source);
    source_view.SetReadOnlyEnabled(true);
    source_view.SetShowWhitespacesEnabled(false);
}
