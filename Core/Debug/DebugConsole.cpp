#include "DebugConsole.h"
#include "DebugDraw.h"
#include <iostream>
#include <sstream>
#include <algorithm>

DebugConsole& DebugConsole::Instance() {
    static DebugConsole instance;
    return instance;
}

DebugConsole::DebugConsole() {
    RegisterBuiltinCommands();
}

void DebugConsole::AddEntry(LogLevel level, const std::string& msg) {
    mLog.push_back({level, msg});
    if (mLog.size() > MAX_LOG_ENTRIES) {
        mLog.erase(mLog.begin());
    }

    // Also output to stdout/stderr
    switch (level) {
        case LogLevel::Info:    std::cout << "[INFO] " << msg << std::endl; break;
        case LogLevel::Warning: std::cout << "[WARN] " << msg << std::endl; break;
        case LogLevel::Error:   std::cerr << "[ERROR] " << msg << std::endl; break;
    }
}

void DebugConsole::RegisterCommand(const std::string& name, const std::string& help, CommandFn fn) {
    mCommands[name] = {help, std::move(fn)};
}

void DebugConsole::Execute(const std::string& input) {
    if (input.empty()) return;

    Log("> " + input);

    // Parse command and arguments
    std::istringstream iss(input);
    std::vector<std::string> tokens;
    std::string token;
    while (iss >> token) {
        tokens.push_back(token);
    }

    if (tokens.empty()) return;

    std::string cmd = tokens[0];
    std::vector<std::string> args(tokens.begin() + 1, tokens.end());

    auto it = mCommands.find(cmd);
    if (it != mCommands.end()) {
        std::string result = it->second.fn(args);
        if (!result.empty()) {
            Log(result);
        }
    } else {
        Error("Unknown command: " + cmd + ". Type 'help' for a list.");
    }
}

void DebugConsole::RegisterBuiltinCommands() {
    RegisterCommand("help", "Show available commands", [this](const std::vector<std::string>&) -> std::string {
        std::string result = "Available commands:";
        std::vector<std::string> sorted;
        for (auto& [name, def] : mCommands) {
            sorted.push_back(name + " - " + def.help);
        }
        std::sort(sorted.begin(), sorted.end());
        for (auto& s : sorted) {
            result += "\n  " + s;
        }
        return result;
    });

    RegisterCommand("clear", "Clear console log", [this](const std::vector<std::string>&) -> std::string {
        ClearLog();
        return "";
    });

    RegisterCommand("debug_draw", "Toggle debug draw (on/off)", [](const std::vector<std::string>& args) -> std::string {
        if (!args.empty()) {
            bool on = (args[0] == "on" || args[0] == "1" || args[0] == "true");
            DebugDraw::Instance().SetEnabled(on);
            return std::string("Debug draw: ") + (on ? "ON" : "OFF");
        }
        bool current = DebugDraw::Instance().IsEnabled();
        DebugDraw::Instance().SetEnabled(!current);
        return std::string("Debug draw: ") + (!current ? "ON" : "OFF");
    });

    RegisterCommand("grid", "Toggle debug grid (on/off)", [this](const std::vector<std::string>&) -> std::string {
        // Grid is drawn per-frame in the debug pass, this is a hint
        return "Grid toggled (use debug_draw to control visibility)";
    });
}
