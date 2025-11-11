#include <iostream>
#include <string>

int main() {
  // Flush after every std::cout / std:cerr
  while(true){
    std::cout << std::unitbuf;
    std::cerr << std::unitbuf;

    std::cout << "$ ";
    std::string input;
    std::getline(std::cin,input);
    if(input=="exit 0") return 0;else if(input=="exit 1") return 1;
    std::cout<<input<<": command not found" <<std::endl;
  }
}
