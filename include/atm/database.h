#pragma once

#include "atm/account.h"
#include "atm/transaction.h"

#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace atm {

/// Thrown when the storage backend fails (connection lost, SQL error, ...).
class DatabaseError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/// Outcome of a balance-changing operation.
enum class TxnStatus {
    Ok,
    InsufficientFunds,
    DailyLimitExceeded,
    AccountLocked,
    AccountNotFound,
};

struct TxnResult {
    TxnStatus status;
    std::optional<Transaction> transaction = std::nullopt;  // set only when status == Ok
};

/// Repository interface for accounts and transactions. The ATM talks only to
/// this abstraction, so the same business logic runs on MySQL in production
/// and on an in-memory store in demo mode and unit tests.
///
/// Implementations must make `deposit` and `withdraw` atomic: the balance
/// update and the transaction-log row either both happen or neither does.
class Database {
public:
    virtual ~Database() = default;

    virtual std::optional<Account> findAccountByCard(const std::string& cardNumber) = 0;
    virtual std::optional<Account> findAccountById(int accountId) = 0;

    /// Records a wrong PIN. Locks the card once `maxAttempts` is reached.
    /// Returns the account's failed-attempt count after the increment.
    virtual int registerFailedLogin(int accountId, int maxAttempts) = 0;
    virtual void resetFailedLogins(int accountId) = 0;

    virtual void updatePinHash(int accountId, const std::string& pinHash) = 0;

    virtual TxnResult deposit(int accountId, Paise amount) = 0;

    /// Withdraws `amount` if the balance covers it and today's withdrawals
    /// plus `amount` stay within `dailyLimit`.
    virtual TxnResult withdraw(int accountId, Paise amount, Paise dailyLimit) = 0;

    /// Total withdrawn since local midnight.
    virtual Paise withdrawnToday(int accountId) = 0;

    /// Most recent transactions first.
    virtual std::vector<Transaction> recentTransactions(int accountId, int limit) = 0;
};

}  // namespace atm
