#include "search.hpp"

#include <chrono>
#include <future>

#include "quiesce.tpp"
#include "nega_max.tpp"
#include "timed_search.tpp"

template MoveScore Search::search<White>(Board&, Context&, U16, double, double);
template MoveScore Search::search<Black>(Board&, Context&, U16, double, double);
