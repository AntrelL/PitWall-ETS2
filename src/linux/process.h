#pragma once
#include <optional>
#include <string>
#include <sys/types.h>
#include <vector>

namespace pitwall {
std::string findProgram(const std::string& name);                       // in PATH; empty when missing
pid_t start(const std::vector<std::string>& command, int output = -1);  // own session, output: descriptor for stdout; 0 when it failed
std::string output(const std::vector<std::string>& command);            // the same whatever the result; for threads beside the main loop, which collects the children
std::optional<std::string> capture(const std::vector<std::string>& command);   // stdout; nothing when the program failed
}
