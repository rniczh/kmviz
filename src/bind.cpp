#include "qm.hpp"

#include <emscripten/bind.h>
#include <string>

namespace {

std::string solve(int variables, const std::string &minterms,
                  const std::string &dont_cares) {
  return kmviz::solve_json(variables, minterms, dont_cares);
}

} // namespace

EMSCRIPTEN_BINDINGS(kmviz) { emscripten::function("solve", &solve); }
