#include <iostream>
#include <string>
#include <vector>
#include <sstream>
#include <sys/stat.h>
#include <cstdlib>
#include <unistd.h>
#include <sys/wait.h>
#include <algorithm>
#include <unordered_set>

bool is_builtin(const std::string& cmd) {
    static const std::unordered_set<std::string> builtins =
        {"echo", "exit", "type", "pwd", "cd"};
    return builtins.count(cmd);
}

bool is_executable_file(const std::string& path) {
    struct stat st{};
    return (stat(path.c_str(), &st) == 0) &&
           S_ISREG(st.st_mode) &&
           (st.st_mode & (S_IXUSR | S_IXGRP | S_IXOTH));
}

const std::vector<std::string>& get_path_dirs() {
    static std::vector<std::string> dirs;
    static bool initialized = false;

    if (!initialized) {
        initialized = true;
        const char* path_env = std::getenv("PATH");
        if (!path_env) return dirs;

        std::string s(path_env);
        dirs.reserve(16);

        std::string curr;
        for (char c : s) {
            if (c == ':') {
                if (!curr.empty()) dirs.push_back(std::move(curr));
                curr.clear();
            } else {
                curr += c;
            }
        }
        if (!curr.empty()) dirs.push_back(std::move(curr));
    }
    return dirs;
}

std::string find_in_path(const std::string& cmd) {
    if (cmd.find('/') != std::string::npos) {
        return is_executable_file(cmd) ? cmd : "";
    }

    for (const auto& dir : get_path_dirs()) {
        std::string full = dir + "/" + cmd;
        if (is_executable_file(full)) {
            return full;
        }
    }
    return "";
}

std::vector<std::string> parse_command(const std::string& input) {
    std::vector<std::string> tokens;
    tokens.reserve(8);

    std::istringstream iss(input);
    std::string token;
    while (iss >> token) tokens.push_back(std::move(token));

    return tokens;
}

bool handle_cd(const std::vector<std::string>& args){
    const char* path = nullptr;
    if(args.size() == 1){
        path = getenv("HOME");
        if (!path){
            std::cerr<<"cd: HOME not set"<<std::endl;
            return false;
        }
    }
    else if(args[1] == "~"){
        path = getenv("HOME");
        if (!path){
            std::cerr<<"cd: HOME not set"<<std::endl;
            return false;
        }
    }
    else{
        path= args[1].c_str();
    }
    if(chdir(path)!=0){
        perror("cd: /non-existing-directory:");
        return false;
    }
    return true;
}

void handle_type(const std::string& name) {
    if (is_builtin(name)) {
        std::cout << name << " is a shell builtin\n";
        return;
    }
    std::string path = find_in_path(name);
    if (!path.empty())
        std::cout << name << " is " << path << "\n";
    else
        std::cout << name << ": not found\n";
}

void handle_echo(const std::vector<std::string>& args) {
    for (size_t i = 1; i < args.size(); ++i) {
        if (i > 1) std::cout << " ";
        std::cout << args[i];
    }
    std::cout << "\n";
}

bool execute_external(const std::vector<std::string>& args) {
    std::string exec_path = find_in_path(args[0]);
    if (exec_path.empty()) return false;

    pid_t pid = fork();

    if (pid < 0) {
        std::cerr << "fork failed\n";
        return true;
    }

    if (pid == 0) {
        std::vector<char*> argv(args.size() + 1);
        for (size_t i = 0; i < args.size(); ++i)
            argv[i] = const_cast<char*>(args[i].c_str());
        argv.back() = nullptr;

        execv(exec_path.c_str(), argv.data());
        perror("execv");
        exit(127);
    }

    waitpid(pid, nullptr, 0);
    return true;
}

int main() {
    std::cout << std::unitbuf;
    std::cerr << std::unitbuf;

    std::string input;

    while (true) {
        std::cout << "$ ";
        if (!std::getline(std::cin, input)) break;

        auto args = parse_command(input);
        if (args.empty()) continue;

        const std::string& cmd = args[0];

        if (cmd == "exit") {
            return args.size() > 1 ? std::atoi(args[1].c_str()) : 0;
        }
        else if (cmd == "echo") {
            handle_echo(args);
        }
        else if (cmd == "type") {
            if (args.size() > 1) handle_type(args[1]);
        }
        else if (cmd == "pwd") {
            char buffer[4096];
            if(getcwd(buffer,sizeof(buffer))!= nullptr){
                std::cout<<buffer<<std::endl;
            }
            else{
                perror("pwd");
            }
        }
        else if(cmd == "cd"){
            handle_cd(args);
        }
        else {
            if (!execute_external(args))
                std::cout << cmd << ": command not found\n";
        }
    }

    return 0;
}