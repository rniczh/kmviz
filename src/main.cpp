#include "qm.hpp"

#include <iostream>
#include <string>

namespace {

void usage() {
  std::cerr
      << "usage: kmviz <variables> <minterms> [dont-cares]\n"
      << "  minterms and don't-cares are comma- or space-separated integers\n"
      << "  example: kmviz 4 0,2,8,10,12,13,14,15\n";
}

} // namespace

int main(int argc, char **argv) {
  if (argc < 3 || argc > 4) {
    usage();
    return 1;
  }
  int variables = 0;
  try {
    variables = std::stoi(argv[1]);
  } catch (const std::exception &) {
    std::cerr << "variables must be an integer\n";
    return 1;
  }

  const kmviz::Parsed onset = kmviz::parse_terms(argv[2]);
  if (!onset.ok) {
    std::cerr << onset.error << "\n";
    return 1;
  }
  const kmviz::Parsed dc =
      argc == 4 ? kmviz::parse_terms(argv[3]) : kmviz::Parsed{true, "", {}};
  if (!dc.ok) {
    std::cerr << dc.error << "\n";
    return 1;
  }

  const kmviz::Solution solution =
      kmviz::minimize(variables, onset.values, dc.values);
  if (!solution.ok) {
    std::cerr << solution.error << "\n";
    return 1;
  }
  std::cout << solution.expression << "\n";
  for (const kmviz::Prime &prime : solution.primes) {
    std::cout << prime.expr;
    if (prime.essential) {
      std::cout << " essential";
    } else if (prime.used) {
      std::cout << " cover";
    }
    std::cout << "\n";
  }
  return 0;
}
