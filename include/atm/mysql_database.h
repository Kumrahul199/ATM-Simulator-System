#pragma once

#include "atm/database.h"
#include "atm/db_config.h"

#include <memory>
#include <mutex>

namespace atm {

/// Database implementation backed by MySQL through the libmysqlclient C API.
///
/// * Every query that takes user input is a server-side prepared statement
///   with bound parameters, so SQL injection is not possible.
/// * Deposits and withdrawals run inside one SQL transaction that locks the
///   account row (SELECT ... FOR UPDATE), updates the balance and inserts the
///   transaction-log row; any failure rolls the whole thing back.
class MySqlDatabase : public Database {
public:
    explicit MySqlDatabase(const DbConfig& config);
    ~MySqlDatabase() override;

    MySqlDatabase(const MySqlDatabase&) = delete;
    MySqlDatabase& operator=(const MySqlDatabase&) = delete;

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
    TxnResult applyTransaction(int accountId, Transaction::Type type, Paise amount,
                               Paise dailyLimit);

    struct Connection;                  // wraps MYSQL*; keeps mysql.h out of this header
    std::unique_ptr<Connection> conn_;
    std::mutex mutex_;  // one connection, so serialise access to it
};

}  // namespace atm
