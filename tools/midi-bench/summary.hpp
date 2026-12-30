#pragma once
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <vector>
#include "wire.hpp"

namespace bench {
inline const char* outcome(int value) {
  if (value == kTimeout) return "timeout";
  if (value == kTxError) return "tx_error";
  if (value == kWrongNote) return "wrong_note";
  if (value < 0 || value >= kTimeout) return "protocol_error";
  return "ok";
}

inline double median(const std::vector<int>& sorted) {
  const auto n = sorted.size();
  return (sorted[(n - 1) / 2] + sorted[n / 2]) / 2.0;
}
inline int percentile(const std::vector<int>& sorted, double f) {
  return sorted[static_cast<std::size_t>(std::ceil(f * sorted.size())) - 1];
}
inline void summary(std::vector<int> values, int n) {
  std::cout << "OK " << values.size() << "/" << n << "  missing/error "
            << n - values.size() << "\n";
  if (values.empty()) return;
  std::sort(values.begin(), values.end());
  std::cout << std::fixed << std::setprecision(3) << "RTT ms: min "
            << values.front()/1000. << "  median " << median(values)/1000.
            << "  mean " << std::accumulate(values.begin(), values.end(), 0.)/values.size()/1000.
            << "  p95 " << percentile(values, .95)/1000.
            << "  p99 " << percentile(values, .99)/1000.
            << "  max " << values.back()/1000. << "\n";
}
}  // namespace bench
