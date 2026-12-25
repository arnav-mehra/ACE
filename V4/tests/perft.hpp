#pragma once

#include "position/board.hpp"
#include "position/context.hpp"
#include <charconv>
#include <chrono>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>

namespace Perft {
    using Histogram = std::map<std::string, U64>;

    struct Stats {
        int init_depth = 0;
        Histogram move_hist;
    };

    inline Histogram read_solution(std::istream& input) {
        Histogram result;
        std::string line;
        while (std::getline(input, line)) {
            std::istringstream row(line);
            std::string move, count, extra;
            if (!(row >> move)) continue;
            if (move.size() < 2 || move.back() != ':' || !(row >> count) || row >> extra)
                throw std::runtime_error("Invalid perft row: " + line);
            move.pop_back();
            U64 nodes;
            const auto end = count.data() + count.size();
            const auto [ptr, ec] = std::from_chars(count.data(), end, nodes);
            if (ec != std::errc{} || ptr != end || !result.emplace(move, nodes).second)
                throw std::runtime_error("Invalid or duplicate perft row: " + line);
        }
        if (input.bad() || result.empty()) throw std::runtime_error("Unreadable or empty perft solution");
        return result;
    }

    inline Histogram read_solution_file(const std::string& path) {
        std::ifstream file(path);
        if (!file) throw std::runtime_error("Cannot open perft solution: " + path);
        return read_solution(file);
    }

    inline void compare(const Histogram& actual, const Histogram& expected) {
        for (const auto& [move, nodes] : expected) {
            auto found = actual.find(move);
            if (found == actual.end()) throw std::runtime_error("Missing move: " + move);
            if (found->second != nodes)
                throw std::runtime_error(move + ": expected " + std::to_string(nodes)
                                         + ", got " + std::to_string(found->second));
        }
        for (const auto& [move, nodes] : actual)
            if (!expected.contains(move)) throw std::runtime_error("Unexpected move: " + move);
    }

    template<class Color>
    U64 _run(Board& b, Context& ctx, int depth, Stats& stats) {
        constexpr bool turn = std::is_same<Color, White>::value;
        if (depth == 0) return 1;
        if (depth == stats.init_depth) stats.move_hist.clear();

        MoveList ml;
        const auto safety = b.king_safety<Color>();
        b.gen_moves<Color, GenType::PSEUDOS>(ml, ctx, &safety);
        U64 cnt = 0;
        for (int i = 0; i < ml.size(); i++) {
            Context new_ctx = b.do_generated_move<Color>(ml[i], ctx);
            if (!safety.needs_check(ml[i]) || !b.get_checks<Color>()) {
                U64 res = turn ? _run<Black>(b, new_ctx, depth - 1, stats)
                               : _run<White>(b, new_ctx, depth - 1, stats);
                if (depth == stats.init_depth) stats.move_hist[ml[i].to_string()] = res;
                cnt += res;
            }
            b.undo_move<Color>(ml[i]);
        }
        return cnt;
    }

    template<class Color>
    void run(Board& b, Context& ctx, int depth, const std::string& solution_file = "") {
        if (depth < 0) throw std::invalid_argument("Negative perft depth");
        Stats stats{depth, {}};
        using Clock = std::chrono::steady_clock;
        auto start = Clock::now();
        U64 res = _run<Color>(b, ctx, depth, stats);
        std::chrono::duration<double> elapsed = Clock::now() - start;
        if (!solution_file.empty()) compare(stats.move_hist, read_solution_file(solution_file));
        else for (const auto& [move, nodes] : stats.move_hist)
            std::cout << move << ": " << nodes << '\n';
        std::cout << elapsed.count() << " s\n";
        std::cout << (res / elapsed.count()) << " n/s\n";
        std::cout << "Nodes searched: " << res << '\n';
    }
}
