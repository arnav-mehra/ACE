#include "engine.hpp"

#include <cmath>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
Parameters read(const std::string& text) {
    std::istringstream in(text);
    return Parameters::read(in);
}

void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
}

int main() {
    for (auto text : {"typo=1", "null_move=2", "neural_eval=7", "killers=0\nkillers=1", "tt_bits=-1",
                      "lmr_extra_depth=2", "lmr_extra_move=3", "lmr_extra_move=257",
                      "lmr=2", "lmr_reduction=0", "lmr_first_move=1",
                      "pvs=1x", "history_power", "mg_pawn_a1=2", "null_reduction=4",
                      "phase_max=0", "killer_slots=5", "poll_bits=32", "root_node_order=2"}) {
        try {
            read(text);
            std::cerr << "Accepted invalid profile " << text << '\n';
            return 1;
        } catch (const std::invalid_argument&) {}
    }
    auto p = read("# one engine only\nneural_eval=0\n null_move = 0 # no pruning\ntt=0\npvs=0\n"
                  "killers=0\nkiller_slots=4\naspiration=0\neg_pawn=104\neg_pawn_a2=23\n"
                  "moves_to_go=10\nincrement_percent=50\n");
    Engine tuned(p), baseline, pesto(read("neural_eval=0"));
    check(baseline.parameters().neural_eval == 6 && baseline.evaluate() == 20,
          "V5 must default to run 077 Search Q16");
    check(!baseline.parameters().root_node_order && read("root_node_order=1").root_node_order,
          "Root node ordering must be opt-in");
    const auto& defaults = baseline.parameters();
    check(defaults.lmr && defaults.lmr_first_move == 4 && defaults.lmr_reduction == 1 &&
          !read("lmr=0").lmr, "LMR must default on and allow opt-out");
    const auto single = read("lmr_extra_move=0");
    check(defaults.lmr_extra_move == 12 && defaults.lmr_extra_depth == 4 &&
          single.lmr && !single.lmr_extra_move, "Use tuned LMR and allow one-ply reductions");
    const auto stepped = read("lmr_extra_move=8\nlmr_extra_depth=5");
    check(stepped.lmr_extra_move == 8 && stepped.lmr_extra_depth == 5,
          "Respect custom LMR thresholds");
    const auto without_order = read("see_order=0");
    check(baseline.parameters().see_order && !without_order.see_order && without_order.qsee,
          "SEE ordering must default on and allow independent opt-out");
    p.null_move = 1;
    check(!tuned.parameters().null_move, "Settings must be copied at construction");
    check(std::abs(p.budget(60, 2) - 7.0) < 1e-9, "Custom clock budget");
    check(std::abs(baseline.parameters().budget(60, 2) - 4.6) < 1e-9, "Default clock budget");

    tuned.search(5);
    baseline.search(5);
    check(!tuned.stats().null_searches && !tuned.stats().pvs_researches &&
          !tuned.stats().killer_hits && !tuned.stats().tt_hits, "Disabled heuristics ran");
    check(baseline.stats().null_searches && baseline.stats().tt_hits, "Default profile changed");
    for (auto fen : {"7k/8/8/8/8/8/P7/4K3 w - - 0 1", "4k3/p7/8/8/8/8/8/7K b - - 0 1"}) {
        check(pesto.set_position(fen) && tuned.set_position(fen), "Load position");
        check(tuned.evaluate() - pesto.evaluate() == (tuned.white_to_move() ? 20 : -20),
              "Material and square changes must mirror and stay local");
    }
    KillerTable table;
    Move quiet(62, 45, Flag::REGULAR);
    quiet.set_metadata(Piece::NA, true);
    table.add_move(true, quiet, 3, p);
    check(table.history[1][62][45] == 9 && !table.has_quiet(quiet, 3, p),
          "Killer switch must leave history enabled");
    table.clear_cells();
    p.history = 0;
    p.killers = 1;
    table.add_move(true, quiet, 3, p);
    check(!table.history[1][62][45] && table.has_quiet(quiet, 3, p),
          "History switch must leave killers enabled");
}
