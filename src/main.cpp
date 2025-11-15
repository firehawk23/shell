#include <iostream>
#include <string>

bool is_builtin(const std::string& cmd){
  return cmd=="exit"|| cmd=="echo"|| cmd=="type";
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
      std::string msg= input.substr(5);
      std::cout<<msg<<std::endl;
    }
    else if(input.rfind("type",0)==0){
      std::string cmd = input.substr(5);
      if(is_builtin(cmd)){
        std::cout<<cmd<<" is a shell builtin"<<std::endl;
      }
      else{
        std::cout<<name<<": not found"<<std::endl;
      }
    }
    else{
      std::cout<<input<<": command not found" <<std::endl;
    }
  }
}
