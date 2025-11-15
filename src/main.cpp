#include <iostream>
#include <string>
#include <vector>
#include <sstream>
#include <sys/stat.h>
#include <cstdlib>

#ifdef _WIN32
    #define X_PERM _S_IEXEC
#else
    #define X_PERM (S_IXUSR | S_IXGRP | S_IXOTH)
#endif


bool is_builtin(const std::string& cmd){
  static const std::vector<std::string> builtins = { "echo", "exit", "type" };
  return std::find(builtins.begin(), builtins.end(), cmd) != builtins.end();
}

bool is_executable_file(const std::string& path){
  struct stat st{};
  return (stat(path.c_str(),&st)==0) && (st.st_mode & S_IFREG) && (st.st_mode & X_PERM);
}

std::vector<std::string> split(const std::string& s,char delimiter){
  std::vector<std::string> out;
  std::stringstream ss(s);
  std::string item;
  while (std::getline(ss,item,delimiter))
  {
    if (!item.empty()) out.push_back(item);
  }
  return out;
}

void handle_type(const std::string& name){
  if(is_builtin(name)){
    std::cout<<name<<" is a shell builtin"<<std::endl;
    return;
  }
  const char* path_env = std::getenv("PATH");
  if(!path_env){
    std::cout<<name<<": not found"<<std::endl;
    return;
  }

  for(const auto& dir: split(path_env,':')){
    std::string full = dir+"/"+name;
    if(is_executable_file(full)){
      std::cout << name << " is " << full << std::endl;
      return;
    }
  }

  std::cout<<name<<": not found"<<std::endl;
  return;
}

int main() {
  while(true){
    // Flush after every std::cout / std:cerr
    std::cout << std::unitbuf;
    std::cerr << std::unitbuf;

    std::cout << "$ ";
    std::string input;
    std::getline(std::cin,input);
    if(input=="exit 0") return 0;
    else if(input=="exit 1") return 1;
    else if(input.rfind("echo",0)==0){
      std::cout<<input.substr(5)<<std::endl;
    }
    else if(input.rfind("type",0)==0){
      handle_type(input.substr(5));
    }
    else{
      std::cout<<input<<": command not found" <<std::endl;
    }
  }
}
