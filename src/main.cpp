#include <iostream>
#include <string>
#include <vector>
#include <sstream>
#include <sys/stat.h>
#include <cstdlib>
#include <unistd.h>
#include <sys/wait.h>
#include <algorithm>

#ifdef _WIN32
    #define X_PERM _S_IEXEC
#else
    #define X_PERM (S_IXUSR | S_IXGRP | S_IXOTH)
#endif

// Check if command is a builtin
bool is_builtin(const std::string& cmd) {
  static const std::vector<std::string> builtins = {"echo", "exit", "type"};
  return std::find(builtins.begin(), builtins.end(), cmd) != builtins.end();
}

// Check if a file exists and is executable
bool is_executable_file(const std::string& path) {
  struct stat st{};
  return (stat(path.c_str(), &st) == 0) && 
         (st.st_mode & S_IFREG) && 
         (st.st_mode & X_PERM);
}

// Split PATH environment variable
std::vector<std::string> split_path(const std::string& s, char delimiter) {
  std::vector<std::string> out;
  std::stringstream ss(s);
  std::string item;
  while (std::getline(ss, item, delimiter)) {
    if (!item.empty()) out.push_back(item);
  }
  return out;
}

// Parse command line into tokens
std::vector<std::string> parse_command(const std::string& input) {
  std::vector<std::string> tokens;
  std::istringstream iss(input);
  std::string token;
  while (iss >> token) {
    tokens.push_back(token);
  }
  return tokens;
}

// Find executable in PATH
std::string find_in_path(const std::string& cmd) {
  const char* path_env = std::getenv("PATH");
  if (!path_env) return "";
  
  for (const auto& dir : split_path(path_env, ':')) {
    std::string full_path = dir + "/" + cmd;
    if (is_executable_file(full_path)) {
      return full_path;
    }
  }
  return "";
}

// Handle 'type' command
void handle_type(const std::string& name) {
  if (is_builtin(name)) {
    std::cout << name << " is a shell builtin" << std::endl;
    return;
  }
  
  std::string path = find_in_path(name);
  if (!path.empty()) {
    std::cout << name << " is " << path << std::endl;
  } else {
    std::cout << name << ": not found" << std::endl;
  }
}

// Handle 'echo' command
void handle_echo(const std::vector<std::string>& args) {
  for (size_t i = 1; i < args.size(); ++i) {
    if (i > 1) std::cout << " ";
    std::cout << args[i];
  }
  std::cout << std::endl;
}

// Execute external program
bool execute_external(const std::vector<std::string>& args) {
  std::string exec_path = find_in_path(args[0]);
  
  if (exec_path.empty()) {
    return false; // Command not found
  }
  
  pid_t pid = fork();
  
  if (pid < 0) {
    std::cerr << "Fork failed" << std::endl;
    return true;
  }
  
  if (pid == 0) {
    // Child process
    std::vector<char*> argv;
    for (const auto& arg : args) {
      argv.push_back(const_cast<char*>(arg.c_str()));
    }
    argv.push_back(nullptr); // NULL-terminated array
    
    execv(exec_path.c_str(), argv.data());
    
    // If execv returns, it failed
    std::cerr << "Failed to execute " << args[0] << std::endl;
    exit(EXIT_FAILURE);
  } else {
    // Parent process - wait for child to complete
    int status;
    waitpid(pid, &status, 0);
  }
  
  return true;
}

int main() {
  // Flush after every std::cout / std::cerr
  std::cout << std::unitbuf;
  std::cerr << std::unitbuf;
  
  while (true) {
    std::cout << "$ ";
    std::string input;
    std::getline(std::cin, input);
    
    if (input.empty()) continue;
    
    std::vector<std::string> args = parse_command(input);
    if (args.empty()) continue;
    
    const std::string& cmd = args[0];
    
    // Handle builtin commands
    if (cmd == "exit") {
      int exit_code = 0;
      if (args.size() > 1) {
        exit_code = std::atoi(args[1].c_str());
      }
      return exit_code;
    } 
    else if (cmd == "echo") {
      handle_echo(args);
    } 
    else if (cmd == "type") {
      if (args.size() > 1) {
        handle_type(args[1]);
      }
    } 
    else {
      // Try to execute as external program
      if (!execute_external(args)) {
        std::cout << cmd << ": command not found" << std::endl;
      }
    }
  }
  
  return 0;
}