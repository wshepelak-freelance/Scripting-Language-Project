#include <iostream>
#include <string>

int main(int argc, char** argv) {
    if (argc > 1) {
        std::cout << "TODO: run file " << argv[1] << '\n';
        return 0;
    }
    std::string line;
    while (std::cout << "> " && std::getline(std::cin, line)) {
        std::cout << line << '\n';   // echo for now; lex/parse/eval later
    }
}