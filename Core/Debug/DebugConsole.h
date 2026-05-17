#pragma once
#include <string>
#include <vector>
#include <functional>
#include <unordered_map>
#include <sstream>

class DebugConsole {
public:
    static DebugConsole& Instance();

    enum class LogLevel { Info, Warning, Error };

    struct LogEntry {
        LogLevel level;
        std::string message;
    };

    // Logging
    void Log(const std::string& msg) { AddEntry(LogLevel::Info, msg); }
    void Warn(const std::string& msg) { AddEntry(LogLevel::Warning, msg); }
    void Error(const std::string& msg) { AddEntry(LogLevel::Error, msg); }

    // Command registration
    using CommandFn = std::function<std::string(const std::vector<std::string>&)>;
    void RegisterCommand(const std::string& name, const std::string& help, CommandFn fn);

    // Execute a command string
    void Execute(const std::string& input);

    // Access log
    const std::vector<LogEntry>& GetLog() const { return mLog; }
    void ClearLog() { mLog.clear(); }

    // State
    void SetOpen(bool open) { mOpen = open; }
    bool IsOpen() const { return mOpen; }
    void Toggle() { mOpen = !mOpen; }

    // Input buffer for UI
    std::string& GetInputBuffer() { return mInputBuffer; }

private:
    DebugConsole();

    void AddEntry(LogLevel level, const std::string& msg);
    void RegisterBuiltinCommands();

    struct CommandDef {
        std::string help;
        CommandFn fn;
    };

    bool mOpen = false;
    std::string mInputBuffer;
    std::vector<LogEntry> mLog;
    std::unordered_map<std::string, CommandDef> mCommands;

    static constexpr size_t MAX_LOG_ENTRIES = 500;
};
