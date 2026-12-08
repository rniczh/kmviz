#include "qm.hpp"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <iostream>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace {

int g_failed = 0;

void expect(bool condition, const std::string &detail) {
  if (condition) {
    return;
  }
  std::cerr << "FAIL: " << detail << "\n";
  ++g_failed;
}

std::vector<int> terms(const std::string &text) {
  const kmviz::Parsed parsed = kmviz::parse_terms(text);
  expect(parsed.ok, "parse failed for [" + text + "]: " + parsed.error);
  return parsed.values;
}

std::uint32_t fill_dashes(std::uint32_t value, std::uint32_t dashes, int mask,
                          int variables) {
  int dash_index = 0;
  for (int bit = 0; bit < variables; ++bit) {
    if ((dashes & (1u << bit)) == 0) {
      continue;
    }
    if (mask & (1 << dash_index)) {
      value |= 1u << bit;
    }
    ++dash_index;
  }
  return value;
}

// Reference prime-implicant enumeration: every pattern of 0/1/dash that covers
// the onset.
std::set<std::pair<unsigned, unsigned>>
reference_primes(int variables, const std::vector<int> &onset,
                 const std::vector<int> &dc) {
  std::vector<char> allow(static_cast<std::size_t>(1u << variables), 0);
  std::vector<char> on(allow.size(), 0);
  for (int minterm : onset) {
    on[static_cast<std::size_t>(minterm)] =
        allow[static_cast<std::size_t>(minterm)] = 1;
  }
  for (int minterm : dc) {
    allow[static_cast<std::size_t>(minterm)] = 1;
  }

  struct Imp {
    std::uint32_t value;
    std::uint32_t dashes;
  };
  std::vector<Imp> valid;
  const unsigned limit = 1u << variables;
  for (std::uint32_t dashes = 0; dashes < limit; ++dashes) {
    for (std::uint32_t value = 0; value < limit; ++value) {
      if ((value & dashes) != 0) {
        continue;
      }
      const int width = std::popcount(dashes);
      const int count = 1 << width;
      bool inside = true;
      bool hits = false;
      for (int mask = 0; mask < count; ++mask) {
        const auto minterm = fill_dashes(value, dashes, mask, variables);
        if (!allow[minterm]) {
          inside = false;
          break;
        }
        if (on[minterm]) {
          hits = true;
        }
      }
      if (inside && hits) {
        valid.push_back(Imp{value, dashes});
      }
    }
  }

  std::set<std::pair<unsigned, unsigned>> primes;
  for (const Imp &candidate : valid) {
    bool subsumed = false;
    for (const Imp &other : valid) {
      if (other.dashes == candidate.dashes) {
        continue;
      }
      if (std::popcount(other.dashes) <= std::popcount(candidate.dashes)) {
        continue;
      }
      const bool contains = (candidate.dashes & ~other.dashes) == 0 &&
                            (candidate.value & ~other.dashes) == other.value;
      if (contains) {
        subsumed = true;
        break;
      }
    }
    if (!subsumed) {
      primes.insert({candidate.value, candidate.dashes});
    }
  }
  return primes;
}

struct Score {
  int terms = 0;
  int literals = 0;
  bool operator<(const Score &other) const {
    if (terms != other.terms) {
      return terms < other.terms;
    }
    return literals < other.literals;
  }
  bool operator==(const Score &other) const {
    return terms == other.terms && literals == other.literals;
  }
};

bool covers_minterm(const kmviz::Prime &prime, int minterm) {
  return (static_cast<unsigned>(minterm) & ~prime.dashes) == prime.value;
}

void check_case(const std::string &name, int variables,
                const std::string &onset_text, const std::string &dc_text,
                const std::string &expect_expr) {
  const std::vector<int> onset = terms(onset_text);
  const std::vector<int> dc = terms(dc_text);
  const kmviz::Solution solution = kmviz::minimize(variables, onset, dc);
  expect(solution.ok, name + " returned error: " + solution.error);
  if (!solution.ok) {
    return;
  }
  if (!expect_expr.empty()) {
    expect(solution.expression == expect_expr,
           name + " expression [" + solution.expression + "] != [" +
               expect_expr + "]");
  }

  std::vector<char> on(static_cast<std::size_t>(1u << variables), 0);
  std::vector<char> dont(on.size(), 0);
  for (int minterm : onset) {
    on[static_cast<std::size_t>(minterm)] = 1;
  }
  for (int minterm : dc) {
    dont[static_cast<std::size_t>(minterm)] = 1;
  }

  for (int minterm = 0; minterm < (1 << variables); ++minterm) {
    bool hit = false;
    for (const kmviz::Prime &prime : solution.primes) {
      if (prime.used && covers_minterm(prime, minterm)) {
        hit = true;
      }
    }
    if (on[static_cast<std::size_t>(minterm)]) {
      expect(hit, name + " misses onset minterm " + std::to_string(minterm));
    } else if (!dont[static_cast<std::size_t>(minterm)]) {
      expect(!hit, name + " covers offset minterm " + std::to_string(minterm));
    }
  }

  if (variables <= 6) {
    const auto expected = reference_primes(variables, onset, dc);
    std::set<std::pair<unsigned, unsigned>> got;
    for (const kmviz::Prime &prime : solution.primes) {
      got.insert({prime.value, prime.dashes});
    }
    expect(got == expected, name + " prime set mismatch (got " +
                                std::to_string(got.size()) + ", expected " +
                                std::to_string(expected.size()) + ")");
  }

  const int prime_count = static_cast<int>(solution.primes.size());
  expect(prime_count <= 20,
         name + " has too many primes for an exhaustive cover check");
  if (prime_count > 20) {
    return;
  }

  Score best{1 << 20, 1 << 20};
  const int masks = 1 << prime_count;
  for (int mask = 0; mask < masks; ++mask) {
    bool covers_all = true;
    for (int minterm : onset) {
      bool hit = false;
      for (int i = 0; i < prime_count; ++i) {
        if ((mask & (1 << i)) == 0) {
          continue;
        }
        if (covers_minterm(solution.primes[static_cast<std::size_t>(i)],
                           minterm)) {
          hit = true;
        }
      }
      if (!hit) {
        covers_all = false;
        break;
      }
    }
    if (!covers_all) {
      continue;
    }
    Score score;
    for (int i = 0; i < prime_count; ++i) {
      if ((mask & (1 << i)) == 0) {
        continue;
      }
      ++score.terms;
      score.literals +=
          variables - static_cast<int>(std::popcount(
                          solution.primes[static_cast<std::size_t>(i)].dashes));
    }
    if (score < best) {
      best = score;
    }
  }

  Score got;
  for (const kmviz::Prime &prime : solution.primes) {
    if (!prime.used) {
      continue;
    }
    ++got.terms;
    got.literals += variables - static_cast<int>(std::popcount(prime.dashes));
  }
  expect(got == best, name + " cover is not minimum (terms " +
                          std::to_string(got.terms) + " literals " +
                          std::to_string(got.literals) + ")");

  for (const kmviz::Prime &prime : solution.primes) {
    if (!prime.essential) {
      continue;
    }
    expect(prime.used,
           name + " essential prime " + prime.expr + " was not used");
  }
}

void check_error(const std::string &name, int variables,
                 const std::vector<int> &onset, const std::vector<int> &dc,
                 const std::string &fragment) {
  const kmviz::Solution solution = kmviz::minimize(variables, onset, dc);
  expect(!solution.ok,
         name + " unexpectedly succeeded: " + solution.expression);
  expect(solution.error.find(fragment) != std::string::npos,
         name + " error [" + solution.error + "] missing [" + fragment + "]");
}

} // namespace

int main() {
  check_case("buffer", 2, "1,2,3", "", "A + B");
  check_case("single", 2, "0", "", "A'B'");
  check_case("always one", 2, "0,1,2,3", "", "1");
  check_case("always zero", 2, "", "", "0");
  check_case("half cube", 3, "0,1,2,3", "", "A'");
  check_case("majority", 3, "3,5,6,7", "", "AB + AC + BC");
  check_case("dont cares become C", 3, "1,3,7", "0,2,5", "C");
  check_case("A prime plus pair", 3, "0,1,2,3,7", "", "A' + BC");
  check_case("petrick cyclic", 3, "0,1,2,5,6,7", "", "A'B' + AC + BC'");
  check_case("wrapping corners", 4, "0,2,8,10,12,13,14,15", "", "AB + B'D'");
  check_case("four var tautology", 4, "0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15",
             "", "1");

  std::string first_half;
  for (int i = 0; i < 16; ++i) {
    if (i) {
      first_half += ",";
    }
    first_half += std::to_string(i);
  }
  check_case("five var A complement", 5, first_half, "", "A'");
  check_case("six var pair", 6, "0,1", "", "A'B'C'D'E'");
  check_case("six var with dont care", 6, "0", "1", "A'B'C'D'E'");

  {
    const kmviz::Solution solution =
        kmviz::minimize(3, terms("1,3,7"), terms("0,2,5"));
    expect(solution.ok, "cell check setup");
    bool saw_c = false;
    for (const kmviz::Prime &prime : solution.primes) {
      if (prime.expr != "C") {
        continue;
      }
      saw_c = true;
      const std::vector<int> want{1, 3, 5, 7};
      expect(prime.cells == want, "C should cover the don't-care at minterm 5");
      expect(prime.used && prime.essential, "C should be the essential cover");
    }
    expect(saw_c, "missing prime C");
  }

  {
    const kmviz::Solution duplicated = kmviz::minimize(2, {1, 1, 1}, {});
    const kmviz::Solution once = kmviz::minimize(2, {1}, {});
    expect(duplicated.ok && duplicated.expression == once.expression,
           "duplicates should collapse");
    expect(once.expression == "A'B",
           "minterm 1 of two variables is A'B, got " + once.expression);
  }

  check_error("overlap", 3, {1, 2}, {2}, "both");
  check_error("range", 2, {4}, {}, "out of range");
  check_error("no variables", 0, {}, {}, "between");
  check_error("too many variables", 17, {0}, {}, "between");

  {
    const kmviz::Parsed bad = kmviz::parse_terms("1, x");
    expect(!bad.ok, "letters should not parse");
    const kmviz::Parsed spaced = kmviz::parse_terms(" 1,  2,3 ");
    expect(spaced.ok && spaced.values == std::vector<int>({1, 2, 3}),
           "separator parsing");
    const kmviz::Parsed empty = kmviz::parse_terms("");
    expect(empty.ok && empty.values.empty(), "empty list");
  }

  {
    const std::string json = kmviz::solve_json(4, "0,2,8,10,12,13,14,15", "");
    expect(json.find("\"expression\":\"AB + B'D'\"") != std::string::npos,
           "json expression missing: " + json);
    expect(json.find("\"ok\":true") != std::string::npos,
           "json should succeed");
  }

  if (g_failed != 0) {
    std::cerr << g_failed << " check(s) failed\n";
    return 1;
  }
  std::cout << "all tests passed\n";
  return 0;
}
