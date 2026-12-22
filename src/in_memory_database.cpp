#include "atm/in_memory_database.h"

#include "atm/pin_hasher.h"

#include <algorithm>
#include <ctime>

namespace atm {
namespace {

/// Local calendar day of a time point, as (year, day-of-year).
std::pair<int, int> localDay(Transaction::Clock::time_point tp) {
    const std::time_t t = Transaction::Clock::to_time_t(tp);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    return {local.tm_year, local.tm_yday};
}

}  // namespace

InMemoryDatabase::InMemoryDatabase(ClockFn clock) : clock_(std::move(clock)) {}

int InMemoryDatabase::addAccount(const std::string& cardNumber, const std::string& holderName,
                                 const std::string& pin, Paise balance,
                                 std::uint32_t hashIterations) {
    const std::string hash = security::PinHasher::hash(pin, hashIterations);
    std::lock_guard<std::mutex> lock(mutex_);
    const int id = nextAccountId_++;
    accounts_.emplace(id, Account(id, cardNumber, holderName, hash, balance));
    return id;
}

void InMemoryDatabase::seedDemoAccounts(InMemoryDatabase& db) {
    db.addAccount("4111111111111111", "Asha Verma", "1234", rupees(25'000));
    db.addAccount("4222222222222222", "Rohan Mehta", "4321", rupees(8'500));
    db.addAccount("4333333333333333", "Priya Nair", "2468", rupees(1'20'000));
}

std::optional<Account> InMemoryDatabase::findAccountByCard(const std::string& cardNumber) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& [id, account] : accounts_)
        if (account.cardNumber() == cardNumber) return account;
    return std::nullopt;
}

std::optional<Account> InMemoryDatabase::findAccountById(int accountId) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = accounts_.find(accountId);
    if (it == accounts_.end()) return std::nullopt;
    return it->second;
}

int InMemoryDatabase::registerFailedLogin(int accountId, int maxAttempts) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = accounts_.find(accountId);
    if (it == accounts_.end()) throw DatabaseError("account not found");
    Account& acc = it->second;
    acc.setFailedAttempts(acc.failedAttempts() + 1);
    if (acc.failedAttempts() >= maxAttempts) acc.setLocked(true);
    return acc.failedAttempts();
}

void InMemoryDatabase::resetFailedLogins(int accountId) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = accounts_.find(accountId);
    if (it != accounts_.end()) it->second.setFailedAttempts(0);
}

void InMemoryDatabase::updatePinHash(int accountId, const std::string& pinHash) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = accounts_.find(accountId);
    if (it == accounts_.end()) throw DatabaseError("account not found");
    it->second.setPinHash(pinHash);
}

TxnResult InMemoryDatabase::deposit(int accountId, Paise amount) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = accounts_.find(accountId);
    if (it == accounts_.end()) return {TxnStatus::AccountNotFound, std::nullopt};
    Account& acc = it->second;
    if (acc.isLocked()) return {TxnStatus::AccountLocked, std::nullopt};
    acc.setBalance(acc.balance() + amount);
    return {TxnStatus::Ok, logLocked(accountId, Transaction::Type::Deposit, amount, acc.balance())};
}

TxnResult InMemoryDatabase::withdraw(int accountId, Paise amount, Paise dailyLimit) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = accounts_.find(accountId);
    if (it == accounts_.end()) return {TxnStatus::AccountNotFound, std::nullopt};
    Account& acc = it->second;
    if (acc.isLocked()) return {TxnStatus::AccountLocked, std::nullopt};
    if (amount > acc.balance()) return {TxnStatus::InsufficientFunds, std::nullopt};
    if (withdrawnTodayLocked(accountId) + amount > dailyLimit)
        return {TxnStatus::DailyLimitExceeded, std::nullopt};
    acc.setBalance(acc.balance() - amount);
    return {TxnStatus::Ok,
            logLocked(accountId, Transaction::Type::Withdrawal, amount, acc.balance())};
}

Paise InMemoryDatabase::withdrawnToday(int accountId) {
    std::lock_guard<std::mutex> lock(mutex_);
    return withdrawnTodayLocked(accountId);
}

std::vector<Transaction> InMemoryDatabase::recentTransactions(int accountId, int limit) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<Transaction> out;
    for (auto it = transactions_.rbegin(); it != transactions_.rend(); ++it) {
        if (static_cast<int>(out.size()) >= limit) break;
        if (it->accountId() == accountId) out.push_back(*it);
    }
    return out;
}

Paise InMemoryDatabase::withdrawnTodayLocked(int accountId) const {
    const auto today = localDay(clock_());
    Paise total = 0;
    for (const auto& t : transactions_) {
        if (t.accountId() == accountId && t.type() == Transaction::Type::Withdrawal &&
            localDay(t.timestamp()) == today)
            total += t.amount();
    }
    return total;
}

Transaction InMemoryDatabase::logLocked(int accountId, Transaction::Type type, Paise amount,
                                        Paise balanceAfter) {
    transactions_.emplace_back(nextTransactionId_++, accountId, type, amount, balanceAfter,
                               clock_());
    return transactions_.back();
}

}  // namespace atm
