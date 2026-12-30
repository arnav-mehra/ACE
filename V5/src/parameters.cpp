#include "parameters.hpp"
#include "eval/pesto.hpp"

#include <algorithm>
#include <charconv>
#include <fstream>
#include <map>
#include <stdexcept>

namespace {
// One registry for parsing, bounds checking and machine-readable discovery.
void fields(auto& p, auto emit) {
    emit("qsee", p.qsee, 0, 1);
    emit("null_move", p.null_move, 0, 1);
    emit("null_min_depth", p.null_min_depth, 1, MAX_DEPTH);
    emit("null_reduction", p.null_reduction, 1, MAX_DEPTH);
    emit("null_margin", p.null_margin, -500, 500);
    emit("null_nested", p.null_nested, 0, 1);
    emit("null_nested_offset", p.null_nested_offset, 0, 500);
    emit("aspiration", p.aspiration, 0, 3000);
    emit("aspiration_floor", p.aspiration_floor, 1, 3000);
    emit("aspiration_decay", p.aspiration_decay, 0, 1);
    emit("lmr", p.lmr, 0, 1);
    emit("lmr_first_move", p.lmr_first_move, 2, 256);
    emit("lmr_reduction", p.lmr_reduction, 1, MAX_DEPTH - 1);
    emit("lmr_extra_move", p.lmr_extra_move, 0, 256);
    emit("lmr_extra_depth", p.lmr_extra_depth, 3, MAX_DEPTH);
    emit("pvs", p.pvs, 0, 1);
    emit("pvs_min_depth", p.pvs_min_depth, 1, MAX_DEPTH);
    emit("full_window_moves", p.full_window_moves, 1, 256);
    emit("previous_best", p.previous_best, 0, 1);
    emit("root_node_order", p.root_node_order, 0, 1);
    emit("tt", p.tt, 0, 1);
    emit("tt_bits", p.tt_bits, 8, 22);
    emit("see_order", p.see_order, 0, 1);
    emit("killers", p.killers, 0, 1);
    emit("killer_slots", p.killer_slots, 1, 4);
    emit("history", p.history, 0, 1);
    emit("history_power", p.history_power, 1, 3);
    emit("quiet_cap", p.quiet_cap, 0, 1024);
    emit("killer_offset", p.killer_offset, -256, 256);
    emit("capture_promotion_penalty", p.capture_promotion_penalty, 0, 256);
    emit("adaptive_time", p.adaptive_time, 0, 1);
    emit("stable_depths", p.stable_depths, 2, MAX_DEPTH);
    emit("score_drop_cp", p.score_drop_cp, 1, 3000);
    emit("stable_time_percent", p.stable_time_percent, 1, 500);
    emit("normal_time_percent", p.normal_time_percent, 1, 500);
    emit("changed_time_percent", p.changed_time_percent, 1, 500);
    emit("drop_time_percent", p.drop_time_percent, 1, 500);
    emit("hard_time_percent", p.hard_time_percent, 100, 500);
    emit("moves_to_go", p.moves_to_go, 1, 200);
    emit("increment_percent", p.increment_percent, 0, 100);
    emit("reserve_percent", p.reserve_percent, 0, 100);
    emit("reserve_ms", p.reserve_ms, 0, 10000);
    emit("poll_bits", p.poll_bits, 0, 16);
    emit("neural_eval", p.neural_eval, 0, 6);
    emit("phase_max", p.phase_max, 1, 128);

    const char* names[] = {"pawn", "knight", "bishop", "rook", "queen", "king"};
    for (int pc = 0; pc < 6; ++pc) {
        const std::string piece = names[pc];
        emit("order_" + piece, p.order[pc], 0, 256);
        if (pc >= 1 && pc <= 4) emit("promotion_" + piece, p.promotion[pc-1], 0, 256);
        emit("phase_" + piece, p.phase[pc], 0, 16);
        for (int stage = 0; stage < 2; ++stage) {
            auto prefix = (stage ? "eg_" : "mg_") + piece;
            if (pc != 5) emit(prefix, p.material[stage][pc], 0, 1600);
            for (int sq = 0; sq < 64; ++sq) {
                if (pc == 0 && (sq < 8 || sq >= 56)) continue;
                auto key = prefix + "_" + char('a' + sq % 8) + char('8' - sq / 8);
                emit(key, p.squares[stage][pc][sq], -500, 500);
            }
        }
    }
}

std::string trim(const std::string& s) {
    const auto start = s.find_first_not_of(" \t\r");
    if (start == std::string::npos) return {};
    return s.substr(start, s.find_last_not_of(" \t\r") - start + 1);
}
} // namespace

Parameters::Parameters() {
    for (int pc = 0; pc < 6; ++pc) {
        std::copy_n(PeSTOs::mg_pesto_table[pc], 64, squares[0][pc]);
        std::copy_n(PeSTOs::eg_pesto_table[pc], 64, squares[1][pc]);
    }
}

void Parameters::validate() const {
    fields(*this, [](const std::string& name, int value, int low, int high) {
        if (value < low || value > high)
            throw std::invalid_argument(name + " outside " + std::to_string(low) + ".." + std::to_string(high));
    });
    if (lmr_extra_move && lmr_extra_move < lmr_first_move)
        throw std::invalid_argument("lmr_extra_move must be zero or at least lmr_first_move");
    if (null_min_depth < null_reduction)
        throw std::invalid_argument("null_min_depth must be at least null_reduction");
}

void Parameters::describe(std::ostream& out) const {
    out << "name,value,min,max\n";
    fields(*this, [&](const std::string& name, int value, int low, int high) {
        out << name << ',' << value << ',' << low << ',' << high << '\n';
    });
}

Parameters Parameters::read(std::istream& input) {
    std::map<std::string, int> overrides;
    for (std::string line; std::getline(input, line); ) {
        line = trim(line.substr(0, line.find('#')));
        if (line.empty()) continue;
        const auto split = line.find('=');
        if (split == std::string::npos) throw std::invalid_argument("Expected name=value: " + line);
        const auto name = trim(line.substr(0, split));
        const auto text = trim(line.substr(split + 1));
        int value;
        const auto end = text.data() + text.size();
        const auto [ptr, ec] = std::from_chars(text.data(), end, value);
        if (ec != std::errc{} || ptr != end || name.empty())
            throw std::invalid_argument("Invalid parameter: " + line);
        if (!overrides.emplace(name, value).second)
            throw std::invalid_argument("Duplicate parameter: " + name);
    }
    if (input.bad() || !input.eof()) throw std::runtime_error("Cannot read parameters");
    Parameters result;
    fields(result, [&](const std::string& name, int& value, int, int) {
        if (auto it = overrides.find(name); it != overrides.end()) {
            value = it->second;
            overrides.erase(it);
        }
    });
    if (!overrides.empty()) throw std::invalid_argument("Unknown parameter: " + overrides.begin()->first);
    result.validate();
    return result;
}

Parameters Parameters::load(const std::string& path) {
    std::ifstream file(path);
    if (!file) throw std::runtime_error("Cannot open parameters: " + path);
    return read(file);
}

double Parameters::spendable(double remaining) const {
    remaining = std::max(0.0, remaining);
    return remaining - std::min(reserve_ms / 1000.0, remaining * (reserve_percent / 100.0));
}

int Parameters::soft_percent(int consecutive, int drop_cp) const {
    if (drop_cp >= score_drop_cp) return drop_time_percent;
    if (consecutive >= stable_depths) return stable_time_percent;
    if (consecutive == 1) return changed_time_percent;
    return normal_time_percent;
}

double Parameters::budget(double remaining, double increment, int moves) const {
    remaining = std::max(0.0, remaining);
    const double target = remaining / (moves > 0 ? moves : moves_to_go)
                        + (increment_percent / 100.0) * std::max(0.0, increment);
    return std::min(target, spendable(remaining));
}
