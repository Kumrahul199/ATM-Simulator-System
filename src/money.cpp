#include "atm/money.h"

#include <cstdlib>

namespace atm {

std::string formatMoney(Paise amount) {
    const bool negative = amount < 0;
    const std::int64_t abs = negative ? -amount : amount;
    std::string whole = std::to_string(abs / 100);
    const std::int64_t frac = abs % 100;

    // Indian grouping: last three digits, then groups of two (12,34,567).
    std::string grouped;
    int count = 0;
    bool firstGroup = true;
    for (auto it = whole.rbegin(); it != whole.rend(); ++it) {
        const int groupSize = firstGroup ? 3 : 2;
        if (count == groupSize) {
            grouped.insert(grouped.begin(), ',');
            count = 0;
            firstGroup = false;
        }
        grouped.insert(grouped.begin(), *it);
        ++count;
    }

    std::string out = negative ? "-Rs. " : "Rs. ";
    out += grouped;
    out += '.';
    out += static_cast<char>('0' + frac / 10);
    out += static_cast<char>('0' + frac % 10);
    return out;
}

}  // namespace atm
