#include "network.hpp"
#include "network_output.hpp"

#include <bit>

namespace {
using namespace Neural::Input;
constexpr std::uint32_t bits[] = {
#include "run044.inc"
};
alignas(64) constexpr auto weights = std::bit_cast<std::array<float, std::size(bits)>>(bits);
}

I16 Neural::evaluate044(const Board& board, const Context& ctx, bool white) {
    return Output<weights, 389>::score(Input::accumulate<weights>(board, ctx, white));
}
