#pragma once

#include "atm/money.h"

#include <chrono>
#include <optional>
#include <string>

namespace atm {

/// One logged activity on an account (a row in the `transactions` table).
class Transaction {
public:
    enum class Type { Deposit, Withdrawal };
    using Clock = std::chrono::system_clock;

    Transaction(long long id, int accountId, Type type, Paise amount, Paise balanceAfter,
                Clock::time_point timestamp);

    long long id() const { return id_; }
    int accountId() const { return accountId_; }
    Type type() const { return type_; }
    Paise amount() const { return amount_; }
    Paise balanceAfter() const { return balanceAfter_; }
    Clock::time_point timestamp() const { return timestamp_; }

    /// "2026-12-22 14:05:09" in local time.
    std::string formattedTimestamp() const;

    /// One mini-statement line, e.g.
    /// "2026-12-22 14:05:09  WITHDRAWAL  -Rs. 2,000.00  bal Rs. 23,000.00"
    std::string toStatementLine() const;

    static std::string typeToString(Type type);                  // "DEPOSIT" / "WITHDRAWAL"
    static std::optional<Type> typeFromString(const std::string& s);

private:
    long long id_;
    int accountId_;
    Type type_;
    Paise amount_;
    Paise balanceAfter_;
    Clock::time_point timestamp_;
};

}  // namespace atm
