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
#include <fcntl.h>
#include <sys/types.h>
#include <readline/readline.h>
#include <readline/history.h>
#include <dirent.h>
#include <iomanip>
#include <fstream>

static int last_appended_index = 0;
static int initial_history_length = 0;
static std::string histfile_path;

struct Redirection{
    bool redirect_stdout = false;
    bool redirect_stderr = false;
    bool append_stdout = false;
    bool append_stderr = false;

    std::string stdout_file;
    std::string stderr_file;
};

Redirection parse_redirection(std::vector<std::string>& args){
    Redirection r;
    std::vector<std::string> cleaned;

    for(size_t i=0;i<args.size();i++){
        std::string tok = args[i];

        if(tok=="2>" || tok == "2>>"){
            if(i+1 < args.size()){
                r.redirect_stderr = true;
                r.append_stderr = (tok=="2>>");
                r.stderr_file = args[i+1];
                i++;
            }
            continue;
        }
        if(tok == ">" || tok == "1>" || tok == ">>" || tok == "1>>"){
            if(i+1<args.size()){          
                r.redirect_stdout = true;
                r.append_stdout = (tok == ">>" || tok == "1>>");
                r.stdout_file = args[i+1];
                i++;
            }
            continue;
        }
        
        cleaned.push_back(tok);
    }

    args = std::move(cleaned);
    return r;
}

void apply_redirections(const Redirection& r, int &saved_stdout, int &saved_stderr) {
    saved_stdout = -1;
    saved_stderr = -1;

    if (r.redirect_stdout) {
        int flags = O_WRONLY | O_CREAT | (r.append_stdout ? O_APPEND : O_TRUNC);
        int fd = open(r.stdout_file.c_str(), flags, 0666);
        if (fd >= 0) {
            saved_stdout = dup(STDOUT_FILENO);
            dup2(fd, STDOUT_FILENO);
            close(fd);
        }
    }

    if (r.redirect_stderr) {
        int flags = O_WRONLY | O_CREAT | (r.append_stderr ? O_APPEND : O_TRUNC);
        int fd = open(r.stderr_file.c_str(), flags, 0666);
        if (fd >= 0) {
            saved_stderr = dup(STDERR_FILENO);
            dup2(fd, STDERR_FILENO);
            close(fd);
        }
    }
}

void restore_redirections(int saved_stdout, int saved_stderr) {
    if (saved_stdout != -1) {
        dup2(saved_stdout, STDOUT_FILENO);
        close(saved_stdout);
    }
    if (saved_stderr != -1) {
        dup2(saved_stderr, STDERR_FILENO);
        close(saved_stderr);
    }
}

std::vector<std::string> PATH_EXECUTABLES;

void build_path_cache(){
    const char* path_env = getenv("PATH");
    if(!path_env) return;

    std::string path(path_env);
    std::stringstream ss(path);
    std::string dir;

    while (std::getline(ss,dir,':'))
    {
        DIR* d = opendir(dir.c_str());
        if (!d) continue;

        struct dirent* ent;
        while ((ent= readdir(d)) != nullptr)
        {
            if (ent->d_type == DT_REG || ent->d_type == DT_LNK) {
                PATH_EXECUTABLES.push_back(ent->d_name);
            }
        }
        closedir(d);
    }
    
    std::sort(PATH_EXECUTABLES.begin(),PATH_EXECUTABLES.end());
    PATH_EXECUTABLES.erase(std::unique(PATH_EXECUTABLES.begin(),PATH_EXECUTABLES.end()), PATH_EXECUTABLES.end());
}

static const std::unordered_set<std::string> BUILTINS = {
    "echo", "exit", "type", "pwd", "cd", "history"
};

bool is_builtin(const std::string& cmd) {
    return BUILTINS.count(cmd);
}

bool starts_with(const std::string& s, const std::string& prefix){
    return s.rfind(prefix, 0) == 0;
}

char* builtin_generator(const char* text, int state){
    static auto it = BUILTINS.begin();
    if(state==0) it = BUILTINS.begin();

    while (it!= BUILTINS.end())
    {
        const std::string& name= *it;
        ++it;

        if(starts_with(name, text)){
            return strdup(name.c_str());
        }
    }
    return nullptr;
}

char* path_exec_generator(const char* text, int state){
    static size_t idx = 0;
    if(state == 0) idx = 0;

    while (idx < PATH_EXECUTABLES.size())
    {
        std::string name = PATH_EXECUTABLES[idx++];
        if(starts_with(name, text)){
            return strdup(name.c_str());
        }
    }
    return nullptr;
}

char* file_generator(const char* text, int state){
    static DIR* d = nullptr;
    static std::string dir;
    static std::string prefix;

    if(state == 0){
        std::string t(text);
        size_t slash_pos = t.rfind('/');
        if(slash_pos == std::string::npos){
            dir = ".";
            prefix = t;
        }
        else{
            dir = t.substr(0,slash_pos);
            prefix = t.substr(slash_pos+1);
        }
        d = opendir(dir.c_str());
    }
    if (!d) return nullptr;
    
    struct dirent* ent;
    while ((ent= readdir(d)) != nullptr)
    {
        std::string n(ent->d_name);

        if (!starts_with(n, prefix)) continue;

        std::string full = (dir == ".") ? n : dir + "/" + n;
        return strdup(full.c_str());
    }
    closedir(d);
    d= nullptr;
    return nullptr;
}

char** completion(const char* text, int start, int end){
    rl_attempted_completion_over = 1;

    if(start == 0){
        return rl_completion_matches(text,
            [](const char* t, int st) -> char*{
                char* r = builtin_generator(t,st);
                if(r) return r;
                return path_exec_generator(t, st);
            }
        );
    }
    std::string line(rl_line_buffer);
    std::stringstream ss(line);
    std::string cmd;
    ss >> cmd;

    if (cmd == "cd") {
        return rl_completion_matches(text, file_generator);
    }

    return rl_completion_matches(text, file_generator);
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
    std::string current;
    bool in_single_quotes = false;
    bool in_double_quotes = false;

    for (size_t i = 0; i < input.size(); ++i) {
        char c = input[i];

        if (c == '\'' && !in_double_quotes) {
            in_single_quotes = !in_single_quotes;
            continue;
        }

        if(in_single_quotes){
            current += c;
            continue;
        }

        if (c == '"' && !in_single_quotes) {
            in_double_quotes = !in_double_quotes;
            continue;
        }

        if (in_double_quotes) {
            if (c == '\\' && i + 1 < input.size()) {
                char next = input[i + 1];

                if (next == '"' || next == '\\') {
                    current += next;
                    i++;
                } else {
                    current += '\\';
                }
                continue;
            }

            current += c;
            continue;
        }

        if (c == '\\') {
            if (i + 1 < input.size()) {
                current += input[i + 1];
                i++;
            } else {
                current += '\\';
            }
            continue;
        }

        if (std::isspace(c)) {
            if (!current.empty()) {
                tokens.push_back(current);
                current.clear();
            }
            continue;
        }

        current += c;
    }

    if (!current.empty())
        tokens.push_back(current);

    return tokens;
}

std::vector<std::string> split_by_pipe(const std::string& input) {
    std::vector<std::string> commands;
    std::string current;
    bool in_single_quotes = false;
    bool in_double_quotes = false;
    
    for (size_t i = 0; i < input.size(); ++i) {
        char c = input[i];
        
        if (c == '\'' && !in_double_quotes) {
            in_single_quotes = !in_single_quotes;
            current += c;
            continue;
        }
        
        if (c == '"' && !in_single_quotes) {
            in_double_quotes = !in_double_quotes;
            current += c;
            continue;
        }
        
        if (c == '\\' && !in_single_quotes) {
            current += c;
            if (i + 1 < input.size()) {
                current += input[++i];
            }
            continue;
        }
        
        if (c == '|' && !in_single_quotes && !in_double_quotes) {
            commands.push_back(current);
            current.clear();
            continue;
        }
        
        current += c;
    }
    
    commands.push_back(current);
    return commands;
}

std::string trim(const std::string& s) {
    size_t start = s.find_first_not_of(" \t");
    if (start == std::string::npos) return "";
    size_t end = s.find_last_not_of(" \t");
    return s.substr(start, end - start + 1);
}

bool handle_cd(const std::vector<std::string>& args) {
    if (args.size() != 2) {
        std::cerr << "cd: missing operand\n";
        return false;
    }

    std::string path = args[1];

    if (path == "~") {
        const char* home = getenv("HOME");
        if (!home) {
            std::cerr << "cd: HOME not set\n";
            return false;
        }
        path = home;
    }

    if (chdir(path.c_str()) != 0) {
        std::cerr << "cd: " << path << ": No such file or directory\n";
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

void handle_history(const std::vector<std::string>& args) {
    if (args.size() >= 3) {
        std::string flag = args[1];
        std::string filepath = args[2];
        
        if (flag == "-r") {
            std::ifstream file(filepath);
            if (file.is_open()) {
                std::string line;
                while (std::getline(file, line)) {
                    if (!line.empty()) {
                        add_history(line.c_str());
                    }
                }
                file.close();
            }
            return;
        }
        else if (flag == "-w") {
            std::ofstream file(filepath, std::ios::trunc);
            if (file.is_open()) {
                HIST_ENTRY **hist = history_list();
                if (hist) {
                    for (int i = 0; hist[i]; i++) {
                        file << hist[i]->line << "\n";
                    }
                }
                file.close();
            }
            last_appended_index = history_length;
            return;
        }
        else if (flag == "-a") {
            std::ofstream file(filepath, std::ios::app);
            if (file.is_open()) {
                HIST_ENTRY **hist = history_list();
                if (hist) {
                    for (int i = last_appended_index; i < history_length; i++) {
                        if (hist[i]) {
                            file << hist[i]->line << "\n";
                        }
                    }
                }
                file.close();
            }
            last_appended_index = history_length;
            return;
        }
    }
    
    HIST_ENTRY **hist = history_list();
    if (!hist) return;
    
    int total = history_length;
    int start = 0;
    
    if (args.size() > 1) {
        std::string arg = args[1];
        if (!arg.empty() && arg[0] != '-') {
            int n = std::atoi(arg.c_str());
            if (n > 0 && n < total) {
                start = total - n;
            }
        }
    }
    
    for (int i = start; i < total; i++) {
        if (hist[i]) {
            std::cout << std::setw(5) << (i + history_base) << "  " << hist[i]->line << "\n";
        }
    }
}

void load_history_from_histfile() {
    const char* histfile = getenv("HISTFILE");
    if (!histfile || strlen(histfile) == 0) return;
    
    histfile_path = histfile;
    
    std::ifstream file(histfile_path);
    if (file.is_open()) {
        std::string line;
        while (std::getline(file, line)) {
            if (!line.empty()) {
                add_history(line.c_str());
            }
        }
        file.close();
    }
    
    initial_history_length = history_length;
    last_appended_index = history_length;
}

void save_history_to_histfile() {
    if (histfile_path.empty()) return;
    
    std::ofstream file(histfile_path, std::ios::app);
    if (file.is_open()) {
        HIST_ENTRY **hist = history_list();
        if (hist) {
            for (int i = initial_history_length; i < history_length; i++) {
                if (hist[i]) {
                    file << hist[i]->line << "\n";
                }
            }
        }
        file.close();
    }
}

void execute_builtin_in_child(const std::vector<std::string>& args) {
    const std::string& cmd = args[0];
    
    if (cmd == "echo") {
        handle_echo(args);
    } else if (cmd == "type") {
        if (args.size() > 1) handle_type(args[1]);
    } else if (cmd == "pwd") {
        char buffer[4096];
        if (getcwd(buffer, sizeof(buffer)) != nullptr) {
            std::cout << buffer << std::endl;
        } else {
            perror("pwd");
        }
    } else if (cmd == "cd") {
        handle_cd(args);
    } else if (cmd == "history") {
        handle_history(args);
    } else if (cmd == "exit") {
    }
    std::cout.flush();
}

void execute_pipeline(const std::vector<std::string>& pipeline_cmds) {
    int num_cmds = pipeline_cmds.size();
    
    std::vector<int> pipe_fds(2 * (num_cmds - 1));
    for (int i = 0; i < num_cmds - 1; i++) {
        if (pipe(&pipe_fds[2 * i]) < 0) {
            perror("pipe");
            return;
        }
    }
    
    std::vector<pid_t> pids;
    
    for (int i = 0; i < num_cmds; i++) {
        std::string cmd_str = trim(pipeline_cmds[i]);
        auto args = parse_command(cmd_str);
        if (args.empty()) continue;
        
        Redirection redirect = parse_redirection(args);
        if (args.empty()) continue;
        
        const std::string& cmd = args[0];
        
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            for (size_t j = 0; j < pipe_fds.size(); j++) {
                close(pipe_fds[j]);
            }
            return;
        }
        
        if (pid == 0) {            
            if (i > 0) {
                dup2(pipe_fds[2 * (i - 1)], STDIN_FILENO);
            }
            
            if (i < num_cmds - 1) {
                dup2(pipe_fds[2 * i + 1], STDOUT_FILENO);
            }
            
            for (size_t j = 0; j < pipe_fds.size(); j++) {
                close(pipe_fds[j]);
            }
            
            if (redirect.redirect_stdout) {
                int flags = O_WRONLY | O_CREAT | (redirect.append_stdout ? O_APPEND : O_TRUNC);
                int fd = open(redirect.stdout_file.c_str(), flags, 0666);
                if (fd >= 0) {
                    dup2(fd, STDOUT_FILENO);
                    close(fd);
                }
            }
            if (redirect.redirect_stderr) {
                int flags = O_WRONLY | O_CREAT | (redirect.append_stderr ? O_APPEND : O_TRUNC);
                int fd = open(redirect.stderr_file.c_str(), flags, 0666);
                if (fd >= 0) {
                    dup2(fd, STDERR_FILENO);
                    close(fd);
                }
            }
            
            if (is_builtin(cmd)) {
                execute_builtin_in_child(args);
                exit(0);
            } else {
                std::string exec_path = find_in_path(cmd);
                if (exec_path.empty()) {
                    std::cerr << cmd << ": command not found\n";
                    exit(127);
                }
                
                std::vector<char*> argv(args.size() + 1);
                for (size_t j = 0; j < args.size(); j++) {
                    argv[j] = const_cast<char*>(args[j].c_str());
                }
                argv.back() = nullptr;
                
                execv(exec_path.c_str(), argv.data());
                perror("execv");
                exit(127);
            }
        }
        
        pids.push_back(pid);
    }
    
    for (size_t i = 0; i < pipe_fds.size(); i++) {
        close(pipe_fds[i]);
    }
    
    for (pid_t p : pids) {
        waitpid(p, nullptr, 0);
    }
}

bool execute_external(const std::vector<std::string>& args, const Redirection& redirect) {
    std::string exec_path = find_in_path(args[0]);
    if (exec_path.empty()) return false;

    pid_t pid = fork();

    if (pid < 0) {
        std::cerr << "fork failed\n";
        return true;
    }

    if (pid == 0) {
        if(redirect.redirect_stdout){
            int flags = O_WRONLY | O_CREAT | (redirect.append_stdout? O_APPEND : O_TRUNC);
            int fd = open(redirect.stdout_file.c_str(), flags, 0666);
            if(fd>=0){
                dup2(fd,STDOUT_FILENO);
                close(fd);
            }
        }
        if(redirect.redirect_stderr){
            int flags = O_WRONLY | O_CREAT | (redirect.append_stderr? O_APPEND : O_TRUNC);
            int fd = open(redirect.stderr_file.c_str(), flags, 0666);
            if(fd>=0){
                dup2(fd,STDERR_FILENO);
                close(fd);
            }
        }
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

    using_history();
    load_history_from_histfile();
    
    build_path_cache();
    rl_attempted_completion_function = completion;

    while (true) {
        char* line = readline("$ ");
        if (!line) break;

        std::string input(line);
        
        if (!input.empty()) {
            add_history(line);
        }
        
        free(line);

        if (input.empty()) continue;

        std::vector<std::string> pipeline_cmds = split_by_pipe(input);
        
        if (pipeline_cmds.size() > 1) {
            execute_pipeline(pipeline_cmds);
            continue;
        }

        auto args = parse_command(input);
        if (args.empty()) continue;

        Redirection redirect = parse_redirection(args);
        if (args.empty()) continue;
        
        int saved_stdout = -1, saved_stderr = -1;
        apply_redirections(redirect, saved_stdout, saved_stderr);
        const std::string& cmd = args[0];

        if (cmd == "exit") {
            restore_redirections(saved_stdout, saved_stderr);
            save_history_to_histfile();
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
        else if(cmd == "history"){
            handle_history(args);
        }
        else {
            if (!execute_external(args,redirect))
                std::cout << cmd << ": command not found\n";
        }
        restore_redirections(saved_stdout, saved_stderr);
    }

    save_history_to_histfile();
    return 0;
}