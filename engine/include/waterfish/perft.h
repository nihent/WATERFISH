#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>
#include "waterfish/position.h"

namespace waterfish::perft {

uint64_t count(Position& pos, int depth);
std::vector<std::pair<std::string, uint64_t>> divide(Position& pos, int depth);

}  // namespace waterfish::perft
