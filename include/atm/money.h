#pragma once

#include <cstdint>
#include <string>

namespace atm {

/// All money is held as integer paise (1 rupee = 100 paise) so that no
/// floating-point rounding ever touches a balance.
using Paise = std::int64_t;

constexpr Paise rupees(std::int64_t r) { return r * 100; }

/// Formats an amount as e.g. "Rs. 12,345.00" (Indian digit grouping).
std::string formatMoney(Paise amount);

}  // namespace atm
