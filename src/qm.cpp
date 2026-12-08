#include "qm.hpp"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <iterator>
#include <sstream>
#include <utility>

namespace kmviz {
namespace {

struct Raw {
  std::uint32_t value = 0;
  std::uint32_t dashes = 0;

  bool operator<(const Raw &o) const {
    if (dashes != o.dashes) {
      return dashes < o.dashes;
    }
    return value < o.value;
  }
  bool operator==(const Raw &o) const {
    return value == o.value && dashes == o.dashes;
  }
};

int literal_count(const Raw &term, int variables) {
  return variables - static_cast<int>(std::popcount(term.dashes));
}

bool covers(const Raw &term, int minterm) {
  const auto m = static_cast<std::uint32_t>(minterm);
  return (m & ~term.dashes) == term.value;
}

std::string expression_of(const Raw &term, int variables) {
  std::string text;
  for (int i = 0; i < variables; ++i) {
    const int bit = variables - 1 - i;
    if (term.dashes & (1u << bit)) {
      continue;
    }
    text.push_back(static_cast<char>('A' + i));
    if ((term.value & (1u << bit)) == 0) {
      text.push_back('\'');
    }
  }
  if (text.empty()) {
    text = "1";
  }
  return text;
}

std::vector<int> cells_of(const Raw &term) {
  std::vector<int> dash_bits;
  for (int bit = 0; bit < 32; ++bit) {
    if (term.dashes & (1u << bit)) {
      dash_bits.push_back(bit);
    }
  }
  const int width = static_cast<int>(dash_bits.size());
  const int count = 1 << width;
  std::vector<int> cells;
  cells.reserve(static_cast<std::size_t>(count));
  for (int mask = 0; mask < count; ++mask) {
    std::uint32_t minterm = term.value;
    for (int i = 0; i < width; ++i) {
      if (mask & (1 << i)) {
        minterm |= 1u << dash_bits[static_cast<std::size_t>(i)];
      }
    }
    cells.push_back(static_cast<int>(minterm));
  }
  std::sort(cells.begin(), cells.end());
  return cells;
}

bool combine(const Raw &a, const Raw &b, Raw &out) {
  if (a.dashes != b.dashes) {
    return false;
  }
  const std::uint32_t diff = a.value ^ b.value;
  if (diff == 0 || (diff & (diff - 1)) != 0) {
    return false;
  }
  out.dashes = a.dashes | diff;
  out.value = a.value & ~diff;
  return true;
}

// Tabular Quine-McCluskey. Anything that got merged into a bigger group is
// not prime. The same group can show up more than once, so we dedupe each
// round.
bool prime_implicants(const std::vector<int> &terms, std::vector<Raw> &primes,
                      std::string &error) {
  std::vector<Raw> current;
  current.reserve(terms.size());
  for (int minterm : terms) {
    current.push_back(Raw{static_cast<std::uint32_t>(minterm), 0});
  }
  std::sort(current.begin(), current.end());
  current.erase(std::unique(current.begin(), current.end()), current.end());

  primes.clear();
  while (!current.empty()) {
    if (current.size() > 200000) {
      error = "too many implicants to combine";
      return false;
    }
    const int count = static_cast<int>(current.size());
    std::vector<char> used(static_cast<std::size_t>(count), 0);
    std::vector<Raw> next;
    for (int i = 0; i < count; ++i) {
      for (int j = i + 1; j < count; ++j) {
        Raw combined;
        if (!combine(current[static_cast<std::size_t>(i)],
                     current[static_cast<std::size_t>(j)], combined)) {
          continue;
        }
        used[static_cast<std::size_t>(i)] = 1;
        used[static_cast<std::size_t>(j)] = 1;
        next.push_back(combined);
      }
    }
    for (int i = 0; i < count; ++i) {
      if (!used[static_cast<std::size_t>(i)]) {
        primes.push_back(current[static_cast<std::size_t>(i)]);
      }
    }
    std::sort(next.begin(), next.end());
    next.erase(std::unique(next.begin(), next.end()), next.end());
    current.swap(next);
  }
  std::sort(primes.begin(), primes.end());
  primes.erase(std::unique(primes.begin(), primes.end()), primes.end());
  return true;
}

struct Cost {
  int terms = 0;
  int literals = 0;
  bool operator<(const Cost &other) const {
    if (terms != other.terms) {
      return terms < other.terms;
    }
    return literals < other.literals;
  }
  bool operator==(const Cost &other) const {
    return terms == other.terms && literals == other.literals;
  }
};

std::vector<int> greedy_cover(const std::vector<int> &candidates,
                              const std::vector<int> &minterms,
                              const std::vector<Raw> &raw,
                              const std::vector<std::string> &exprs,
                              int variables) {
  std::vector<int> uncovered = minterms;
  std::vector<char> alive(candidates.size(), 1);
  std::vector<int> chosen;
  while (!uncovered.empty()) {
    int best = -1;
    int best_cover = -1;
    int best_literals = 0;
    std::string best_expr;
    for (std::size_t i = 0; i < candidates.size(); ++i) {
      if (!alive[i]) {
        continue;
      }
      int covered = 0;
      for (int minterm : uncovered) {
        if (covers(raw[static_cast<std::size_t>(candidates[i])], minterm)) {
          ++covered;
        }
      }
      if (covered <= 0) {
        continue;
      }
      const int literals = literal_count(
          raw[static_cast<std::size_t>(candidates[i])], variables);
      const std::string &expr = exprs[static_cast<std::size_t>(candidates[i])];
      const bool better = covered > best_cover ||
                          (covered == best_cover && literals < best_literals) ||
                          (covered == best_cover && literals == best_literals &&
                           (best < 0 || expr < best_expr));
      if (!better) {
        continue;
      }
      best = static_cast<int>(i);
      best_cover = covered;
      best_literals = literals;
      best_expr = expr;
    }
    if (best < 0) {
      break;
    }
    const int prime = candidates[static_cast<std::size_t>(best)];
    chosen.push_back(prime);
    alive[static_cast<std::size_t>(best)] = 0;
    std::vector<int> still;
    for (int minterm : uncovered) {
      if (!covers(raw[static_cast<std::size_t>(prime)], minterm)) {
        still.push_back(minterm);
      }
    }
    uncovered.swap(still);
  }
  return chosen;
}

// Petrick: product-of-sums over the primes that cover each remaining minterm,
// then the product with the fewest terms and, on a tie, the fewest literals.
// A last tie is broken by the sorted expression list so the result is stable.
bool petrick_cover(const std::vector<int> &candidates,
                   const std::vector<int> &minterms,
                   const std::vector<Raw> &raw,
                   const std::vector<std::string> &exprs, int variables,
                   std::vector<int> &chosen, std::string &error) {
  chosen.clear();
  if (minterms.empty()) {
    return true;
  }
  if (candidates.empty()) {
    error = "internal: minterm not covered by any prime";
    return false;
  }
  if (candidates.size() > 64) {
    chosen = greedy_cover(candidates, minterms, raw, exprs, variables);
    return true;
  }

  std::vector<std::uint64_t> clauses;
  clauses.reserve(minterms.size());
  for (int minterm : minterms) {
    std::uint64_t clause = 0;
    for (std::size_t i = 0; i < candidates.size(); ++i) {
      if (covers(raw[static_cast<std::size_t>(candidates[i])], minterm)) {
        clause |= 1ull << i;
      }
    }
    if (clause == 0) {
      error = "internal: minterm not covered by any prime";
      return false;
    }
    clauses.push_back(clause);
  }

  std::vector<std::uint64_t> products{0};
  bool exact = true;
  for (std::uint64_t clause : clauses) {
    std::vector<std::uint64_t> next;
    next.reserve(products.size() * 2);
    for (std::uint64_t product : products) {
      if ((product & clause) != 0) {
        next.push_back(product);
        continue;
      }
      std::uint64_t options = clause;
      while (options != 0) {
        const std::uint64_t bit = options & -options;
        options ^= bit;
        next.push_back(product | bit);
      }
    }
    std::sort(next.begin(), next.end());
    next.erase(std::unique(next.begin(), next.end()), next.end());

    std::vector<std::uint64_t> kept;
    kept.reserve(next.size());
    for (std::size_t i = 0; i < next.size(); ++i) {
      bool dominated = false;
      for (std::size_t j = 0; j < next.size(); ++j) {
        if (i == j) {
          continue;
        }
        if (next[j] != next[i] && (next[j] & next[i]) == next[j]) {
          dominated = true;
          break;
        }
      }
      if (!dominated) {
        kept.push_back(next[i]);
      }
    }
    if (kept.size() > 4096) {
      exact = false;
      break;
    }
    products.swap(kept);
  }

  if (!exact) {
    chosen = greedy_cover(candidates, minterms, raw, exprs, variables);
    return true;
  }
  if (products.empty()) {
    error = "internal: Petrick expansion produced no cover";
    return false;
  }

  const auto cost_of = [&](std::uint64_t mask) {
    Cost cost;
    for (std::size_t i = 0; i < candidates.size(); ++i) {
      if ((mask & (1ull << i)) == 0) {
        continue;
      }
      ++cost.terms;
      cost.literals += literal_count(
          raw[static_cast<std::size_t>(candidates[i])], variables);
    }
    return cost;
  };
  const auto key_of = [&](std::uint64_t mask) {
    std::vector<std::string> names;
    for (std::size_t i = 0; i < candidates.size(); ++i) {
      if ((mask & (1ull << i)) == 0) {
        continue;
      }
      names.push_back(exprs[static_cast<std::size_t>(candidates[i])]);
    }
    std::sort(names.begin(), names.end());
    return names;
  };

  std::uint64_t best_mask = products.front();
  Cost best_cost = cost_of(best_mask);
  std::vector<std::string> best_key = key_of(best_mask);
  for (std::uint64_t mask : products) {
    const Cost cost = cost_of(mask);
    const std::vector<std::string> key = key_of(mask);
    if (cost < best_cost || (cost == best_cost && key < best_key)) {
      best_mask = mask;
      best_cost = cost;
      best_key = key;
    }
  }
  for (std::size_t i = 0; i < candidates.size(); ++i) {
    if ((best_mask & (1ull << i)) != 0) {
      chosen.push_back(candidates[i]);
    }
  }
  return true;
}

std::vector<int> sorted_unique(std::vector<int> values) {
  std::sort(values.begin(), values.end());
  values.erase(std::unique(values.begin(), values.end()), values.end());
  return values;
}

std::string json_escape(const std::string &text) {
  std::string out;
  out.reserve(text.size());
  for (char ch : text) {
    if (ch == '\\' || ch == '"') {
      out.push_back('\\');
    }
    out.push_back(ch);
  }
  return out;
}

} // namespace

Parsed parse_terms(const std::string &text) {
  Parsed parsed;
  parsed.ok = true;
  std::string token;
  const auto flush = [&]() -> bool {
    if (token.empty()) {
      return true;
    }
    for (char ch : token) {
      if (ch < '0' || ch > '9') {
        parsed.ok = false;
        parsed.error = "invalid term: " + token;
        return false;
      }
    }
    unsigned long value = 0;
    for (char ch : token) {
      value = value * 10ul + static_cast<unsigned long>(ch - '0');
      if (value > 1000000ul) {
        parsed.ok = false;
        parsed.error = "term out of range: " + token;
        return false;
      }
    }
    parsed.values.push_back(static_cast<int>(value));
    token.clear();
    return true;
  };

  for (char ch : text) {
    if (ch == ',' || ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r') {
      if (!flush()) {
        return parsed;
      }
    } else {
      token.push_back(ch);
    }
  }
  if (!flush()) {
    return parsed;
  }
  return parsed;
}

Solution minimize(int variables, const std::vector<int> &minterms,
                  const std::vector<int> &dont_cares) {
  Solution solution;
  solution.variables = variables;
  if (variables < 1 || variables > 16) {
    solution.error = "variables must be between 1 and 16";
    return solution;
  }

  const int space = 1 << variables;
  const auto normalize = [&](const std::vector<int> &input, const char *name,
                             std::vector<int> &output) -> bool {
    output = sorted_unique(input);
    for (int minterm : output) {
      if (minterm < 0 || minterm >= space) {
        solution.error =
            std::string(name) + " out of range: " + std::to_string(minterm);
        return false;
      }
    }
    return true;
  };

  std::vector<int> onset;
  std::vector<int> dc;
  if (!normalize(minterms, "minterm", onset) ||
      !normalize(dont_cares, "don't-care", dc)) {
    return solution;
  }
  std::vector<int> overlap;
  std::set_intersection(onset.begin(), onset.end(), dc.begin(), dc.end(),
                        std::back_inserter(overlap));
  if (!overlap.empty()) {
    solution.error = "term listed as both minterm and don't-care: " +
                     std::to_string(overlap.front());
    return solution;
  }
  if (onset.empty()) {
    solution.ok = true;
    solution.expression = "0";
    return solution;
  }
  if (onset.size() + dc.size() > 4096) {
    solution.error = "too many terms";
    return solution;
  }

  std::vector<int> combined = onset;
  combined.insert(combined.end(), dc.begin(), dc.end());
  std::sort(combined.begin(), combined.end());

  std::vector<Raw> raw;
  if (!prime_implicants(combined, raw, solution.error)) {
    return solution;
  }

  std::vector<Raw> kept;
  std::vector<std::string> exprs;
  kept.reserve(raw.size());
  for (const Raw &term : raw) {
    bool hits_onset = false;
    for (int minterm : onset) {
      if (covers(term, minterm)) {
        hits_onset = true;
        break;
      }
    }
    if (!hits_onset) {
      continue;
    }
    kept.push_back(term);
    exprs.push_back(expression_of(term, variables));
  }
  raw.swap(kept);

  std::vector<char> active(raw.size(), 1);
  std::vector<char> essential(raw.size(), 0);
  std::vector<int> chosen;
  std::vector<int> uncovered = onset;

  for (;;) {
    std::vector<int> found;
    for (int minterm : uncovered) {
      int only = -1;
      int count = 0;
      for (std::size_t i = 0; i < raw.size(); ++i) {
        if (!active[i] || !covers(raw[i], minterm)) {
          continue;
        }
        ++count;
        only = static_cast<int>(i);
        if (count > 1) {
          break;
        }
      }
      if (count == 0) {
        solution.error = "internal: minterm not covered by any prime";
        return solution;
      }
      if (count == 1) {
        found.push_back(only);
      }
    }
    if (found.empty()) {
      break;
    }
    std::sort(found.begin(), found.end());
    found.erase(std::unique(found.begin(), found.end()), found.end());
    for (int index : found) {
      if (!active[static_cast<std::size_t>(index)]) {
        continue;
      }
      active[static_cast<std::size_t>(index)] = 0;
      essential[static_cast<std::size_t>(index)] = 1;
      chosen.push_back(index);
    }
    std::vector<int> still;
    for (int minterm : uncovered) {
      bool hit = false;
      for (int index : chosen) {
        if (covers(raw[static_cast<std::size_t>(index)], minterm)) {
          hit = true;
          break;
        }
      }
      if (!hit) {
        still.push_back(minterm);
      }
    }
    uncovered.swap(still);
  }

  std::vector<int> candidates;
  for (std::size_t i = 0; i < raw.size(); ++i) {
    if (!active[i]) {
      continue;
    }
    for (int minterm : uncovered) {
      if (covers(raw[i], minterm)) {
        candidates.push_back(static_cast<int>(i));
        break;
      }
    }
  }
  std::vector<int> rest;
  if (!petrick_cover(candidates, uncovered, raw, exprs, variables, rest,
                     solution.error)) {
    return solution;
  }
  chosen.insert(chosen.end(), rest.begin(), rest.end());
  for (int minterm : onset) {
    bool hit = false;
    for (int index : chosen) {
      if (covers(raw[static_cast<std::size_t>(index)], minterm)) {
        hit = true;
        break;
      }
    }
    if (!hit) {
      solution.error = "internal: cover is incomplete";
      return solution;
    }
  }

  std::vector<std::string> used_names;
  solution.primes.reserve(raw.size());
  for (std::size_t i = 0; i < raw.size(); ++i) {
    Prime prime;
    prime.value = raw[i].value;
    prime.dashes = raw[i].dashes;
    prime.expr = exprs[i];
    prime.cells = cells_of(raw[i]);
    prime.essential = essential[i] != 0;
    prime.used = std::find(chosen.begin(), chosen.end(), static_cast<int>(i)) !=
                 chosen.end();
    if (prime.used) {
      used_names.push_back(prime.expr);
    }
    solution.primes.push_back(std::move(prime));
  }
  std::sort(solution.primes.begin(), solution.primes.end(),
            [](const Prime &a, const Prime &b) { return a.expr < b.expr; });
  std::sort(used_names.begin(), used_names.end());
  std::ostringstream expression;
  for (std::size_t i = 0; i < used_names.size(); ++i) {
    if (i != 0) {
      expression << " + ";
    }
    expression << used_names[i];
  }
  solution.expression = expression.str();
  solution.ok = true;
  return solution;
}

std::string solve_json(int variables, const std::string &minterms,
                       const std::string &dont_cares) {
  const auto emit = [&](const Solution &solution) {
    std::ostringstream out;
    out << "{\"ok\":" << (solution.ok ? "true" : "false") << ",\"error\":\""
        << json_escape(solution.error) << "\""
        << ",\"variables\":" << solution.variables << ",\"expression\":\""
        << json_escape(solution.expression) << "\",\"primes\":[";
    for (std::size_t i = 0; i < solution.primes.size(); ++i) {
      const Prime &prime = solution.primes[i];
      if (i != 0) {
        out << ',';
      }
      out << "{\"expr\":\"" << json_escape(prime.expr) << "\""
          << ",\"essential\":" << (prime.essential ? "true" : "false")
          << ",\"used\":" << (prime.used ? "true" : "false") << ",\"cells\":[";
      for (std::size_t c = 0; c < prime.cells.size(); ++c) {
        if (c != 0) {
          out << ',';
        }
        out << prime.cells[c];
      }
      out << "]}";
    }
    out << "]}";
    return out.str();
  };

  const Parsed onset = parse_terms(minterms);
  if (!onset.ok) {
    Solution failed;
    failed.variables = variables;
    failed.error = onset.error;
    return emit(failed);
  }
  const Parsed dc = parse_terms(dont_cares);
  if (!dc.ok) {
    Solution failed;
    failed.variables = variables;
    failed.error = dc.error;
    return emit(failed);
  }
  return emit(minimize(variables, onset.values, dc.values));
}

} // namespace kmviz
