#pragma once

#include <string>
#include <functional>
#include <iostream>

inline void success(std::string name) {
    std::cout << "\033[1;32m" << name << "\033[0m" << "\n";
}

inline void failure(std::string name) {
    std::cout << "\033[1;31m" << name << "\033[0m" << "\n";
}

inline void chess_assert(std::string name, bool condition) {
    if (!condition) {
        failure("ASSERT FAILED: " + name + ".");
        exit(1);
    }
}

inline void chess_assert(std::function<void(void)> fn, bool condition) {
    if (!condition) {
        failure("ASSERT FAILED.");
        fn();
        exit(1);
    }
}
