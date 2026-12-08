#pragma once

#include <string>
#include <vector>

namespace kmviz {

// prime implicant. `value` holds the fixed bits (dashed bits are 0) and
// `dashes` has a 1 in every position the implicant does not care about.
// Variable A is the most significant bit.
struct Prime {
  unsigned value = 0;
  unsigned dashes = 0;
  std::string expr;
  std::vector<int> cells;
  bool essential = false;
  bool used = false;
};

struct Solution {
  bool ok = false;
  std::string error;
  int variables = 0;
  std::string expression;
  std::vector<Prime> primes;
};

struct Parsed {
  bool ok = false;
  std::string error;
  std::vector<int> values;
};

// Quine-McCluskey solver.
Solution minimize(int variables, const std::vector<int>& minterms,
                  const std::vector<int>& dont_cares);

// Parses a comma- and whitespace-separated list of non-negative integers.
// An empty string parses as an empty list.
Parsed parse_terms(const std::string& text);

// JSON result for the WebAssembly binding.
std::string solve_json(int variables, const std::string& minterms,
                       const std::string& dont_cares);

}  // namespace kmviz
