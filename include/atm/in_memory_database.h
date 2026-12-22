#pragma once

#include "atm/database.h"

#include <functional>
#include <map>
#include <mutex>

namespace atm {

/// Database implementation that keeps everything in memory. Used by
/// `--demo` mode and by the unit tests. The clock is injectable so tests can
/// move time forward (e.g. to check that the daily limit resets at midnight).
class InMemoryDatabase : public Database {
public:
    using Clock = Transaction::Clock;
    using ClockFn = std::function<Clock::time_point()>;

    explicit InMemoryDatabase(ClockFn clock = [] { return Clock::now(); });

    /// Adds an account and returns its id. `pin` is hashed before storing.
    int addAccount(const std::string& cardNumber, const std::string& holderName,
                   const std::string& pin, Paise balance,
                   std::uint32_t hashIterations = 50'000);

    /// The same demo accounts that sql/seed.sql creates.
    static void seedDemoAccounts(InMemoryDatabase& db);

    std::optional<Account> findAccountByCard(const std::string& cardNumber) override;
    std::optional<Account> findAccountById(int accountId) override;
    int registerFailedLogin(int accountId, int maxAttempts) override;
    void resetFailedLogins(int accountId) override;
    void updatePinHash(int accountId, const std::string& pinHash) override;
    TxnResult deposit(int accountId, Paise amount) override;
    TxnResult withdraw(int accountId, Paise amount, Paise dailyLimit) override;
    Paise withdrawnToday(int accountId) override;
    std::vector<Transaction> recentTransactions(int accountId, int limit) override;

private:
    Paise withdrawnTodayLocked(int accountId) const;
    Transaction logLocked(int accountId, Transaction::Type type, Paise amount, Paise balanceAfter);

    ClockFn clock_;
    mutable std::mutex mutex_;
    std::map<int, Account> accounts_;
    std::vector<Transaction> transactions_;
    int nextAccountId_ = 1;
    long long nextTransactionId_ = 1;
};

}  // namespace atm
