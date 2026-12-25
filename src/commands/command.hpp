#ifndef COMMAND_HPP
#define COMMAND_HPP

#include <string>
#include <vector>

namespace miniredis {

// Executes a command and generates a RESP-encoded response.
//
// Parameters:
//   - args: The command name followed by its arguments.
//
// Requires:
//   - Nothing.
//
// Modifies:
//   - Nothing.
//
// Ensures:
//   - Returns a RESP Simple String for PING.
//   - Returns a RESP Bulk String for ECHO.
//   - Returns a RESP error for invalid or unknown commands.
std::string execute_command(const std::vector<std::string>& args);

}  // namespace miniredis

#endif  // COMMAND_HPP