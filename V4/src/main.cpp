#include "parameters.hpp"
#include "uci/uci.hpp"

#include <iostream>
#include <string_view>

int main(int argc, char** argv) {
    try {
        Parameters params;
        if (argc == 2 && std::string_view(argv[1]) == "--list-params") {
            params.describe(std::cout);
            return 0;
        }
        if (argc == 3 && std::string_view(argv[1]) == "--params") {
            params = Parameters::load(argv[2]);
        } else if (argc != 1) {
            std::cerr << "Usage: mychess [--params FILE | --list-params]\n";
            return 1;
        }
        uci::run(params);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
