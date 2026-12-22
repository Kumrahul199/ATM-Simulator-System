#include "atm/mysql_database.h"

#include <mysql.h>

#include <cstring>
#include <ctime>
#include <string>
#include <type_traits>
#include <vector>

namespace atm {

// libmysqlclient uses `bool` (MySQL 8+) or `my_bool` (older / MariaDB) for
// MYSQL_BIND flags; take whichever this header declares.
using BindFlag = std::remove_pointer_t<decltype(MYSQL_BIND{}.is_null)>;

struct MySqlDatabase::Connection {
    MYSQL* handle = nullptr;
};

namespace {

[[noreturn]] void fail(MYSQL* conn, const std::string& what) {
    throw DatabaseError(what + ": " + mysql_error(conn));
}

/// A bound input parameter for a prepared statement.
struct Param {
    enum class Kind { Int, Text } kind;
    long long intValue = 0;
    std::string text;
    unsigned long length = 0;

    static Param integer(long long v) { return {Kind::Int, v, {}, 0}; }
    static Param str(std::string s) { return {Kind::Text, 0, std::move(s), 0}; }
};

/// An output column for a prepared statement.
struct Column {
    enum class Kind { Int, Text, DateTime } kind;
    long long intValue = 0;
    char text[512] = {};
    MYSQL_TIME time{};
    unsigned long length = 0;
    BindFlag isNull = 0;

    explicit Column(Kind k) : kind(k) {}
    std::string asString() const { return std::string(text, std::min<unsigned long>(length, sizeof text)); }
};

/// RAII wrapper around MYSQL_STMT: prepare -> bind -> execute -> fetch.
class Statement {
public:
    Statement(MYSQL* conn, const char* sql) : conn_(conn), stmt_(mysql_stmt_init(conn)) {
        if (!stmt_) fail(conn_, "mysql_stmt_init");
        if (mysql_stmt_prepare(stmt_, sql, static_cast<unsigned long>(std::strlen(sql))) != 0)
            throw DatabaseError(std::string("prepare failed: ") + mysql_stmt_error(stmt_));
    }
    ~Statement() { mysql_stmt_close(stmt_); }
    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;

    void execute(std::vector<Param> params = {}) {
        params_ = std::move(params);
        std::vector<MYSQL_BIND> binds(params_.size());
        for (std::size_t i = 0; i < params_.size(); ++i) {
            std::memset(&binds[i], 0, sizeof(MYSQL_BIND));
            Param& p = params_[i];
            if (p.kind == Param::Kind::Int) {
                binds[i].buffer_type = MYSQL_TYPE_LONGLONG;
                binds[i].buffer = &p.intValue;
            } else {
                p.length = static_cast<unsigned long>(p.text.size());
                binds[i].buffer_type = MYSQL_TYPE_STRING;
                binds[i].buffer = p.text.data();
                binds[i].buffer_length = p.length;
                binds[i].length = &p.length;
            }
        }
        if (!binds.empty() && mysql_stmt_bind_param(stmt_, binds.data()) != 0) raise("bind_param");
        if (mysql_stmt_execute(stmt_) != 0) raise("execute");
    }

    /// Binds output columns; call after execute(), then fetch() row by row.
    void bindResult(std::vector<Column>& columns) {
        resultBinds_.assign(columns.size(), MYSQL_BIND{});
        for (std::size_t i = 0; i < columns.size(); ++i) {
            MYSQL_BIND& b = resultBinds_[i];
            std::memset(&b, 0, sizeof b);
            Column& c = columns[i];
            switch (c.kind) {
                case Column::Kind::Int:
                    b.buffer_type = MYSQL_TYPE_LONGLONG;
                    b.buffer = &c.intValue;
                    break;
                case Column::Kind::Text:
                    b.buffer_type = MYSQL_TYPE_STRING;
                    b.buffer = c.text;
                    b.buffer_length = sizeof c.text;
                    break;
                case Column::Kind::DateTime:
                    b.buffer_type = MYSQL_TYPE_DATETIME;
                    b.buffer = &c.time;
                    break;
            }
            b.length = &c.length;
            b.is_null = &c.isNull;
        }
        if (mysql_stmt_bind_result(stmt_, resultBinds_.data()) != 0) raise("bind_result");
        if (mysql_stmt_store_result(stmt_) != 0) raise("store_result");
    }

    bool fetch() {
        const int rc = mysql_stmt_fetch(stmt_);
        if (rc == MYSQL_NO_DATA) return false;
        if (rc == 1) raise("fetch");
        return true;  // 0 or MYSQL_DATA_TRUNCATED (text columns are size-capped)
    }

    unsigned long long affectedRows() { return mysql_stmt_affected_rows(stmt_); }
    unsigned long long insertId() { return mysql_stmt_insert_id(stmt_); }

private:
    [[noreturn]] void raise(const char* step) {
        throw DatabaseError(std::string(step) + " failed: " + mysql_stmt_error(stmt_));
    }

    MYSQL* conn_;
    MYSQL_STMT* stmt_;
    std::vector<Param> params_;
    std::vector<MYSQL_BIND> resultBinds_;
};

/// Rolls back unless commit() was called. Statements inside are fixed SQL
/// keywords, never user data.
class SqlTransaction {
public:
    explicit SqlTransaction(MYSQL* conn) : conn_(conn) {
        if (mysql_query(conn_, "START TRANSACTION") != 0) fail(conn_, "START TRANSACTION");
    }
    ~SqlTransaction() {
        if (!done_) mysql_query(conn_, "ROLLBACK");
    }
    void commit() {
        if (mysql_query(conn_, "COMMIT") != 0) fail(conn_, "COMMIT");
        done_ = true;
    }

private:
    MYSQL* conn_;
    bool done_ = false;
};

Transaction::Clock::time_point toTimePoint(const MYSQL_TIME& t) {
    std::tm tm{};
    tm.tm_year = static_cast<int>(t.year) - 1900;
    tm.tm_mon = static_cast<int>(t.month) - 1;
    tm.tm_mday = static_cast<int>(t.day);
    tm.tm_hour = static_cast<int>(t.hour);
    tm.tm_min = static_cast<int>(t.minute);
    tm.tm_sec = static_cast<int>(t.second);
    tm.tm_isdst = -1;
    return Transaction::Clock::from_time_t(std::mktime(&tm));
}

constexpr const char* kAccountColumns =
    "SELECT id, card_number, holder_name, pin_hash, balance_paise, failed_attempts, is_locked "
    "FROM accounts ";

std::optional<Account> readAccount(Statement& stmt) {
    std::vector<Column> cols = {Column(Column::Kind::Int),  Column(Column::Kind::Text),
                                Column(Column::Kind::Text), Column(Column::Kind::Text),
                                Column(Column::Kind::Int),  Column(Column::Kind::Int),
                                Column(Column::Kind::Int)};
    stmt.bindResult(cols);
    if (!stmt.fetch()) return std::nullopt;
    return Account(static_cast<int>(cols[0].intValue), cols[1].asString(), cols[2].asString(),
                   cols[3].asString(), cols[4].intValue, static_cast<int>(cols[5].intValue),
                   cols[6].intValue != 0);
}

}  // namespace

MySqlDatabase::MySqlDatabase(const DbConfig& config) : conn_(std::make_unique<Connection>()) {
    conn_->handle = mysql_init(nullptr);
    if (!conn_->handle) throw DatabaseError("mysql_init failed (out of memory)");
    if (!mysql_real_connect(conn_->handle, config.host.c_str(), config.user.c_str(),
                            config.password.c_str(), config.database.c_str(), config.port,
                            nullptr, 0)) {
        const std::string err = mysql_error(conn_->handle);
        mysql_close(conn_->handle);
        conn_->handle = nullptr;
        throw DatabaseError("could not connect to MySQL at " + config.host + ":" +
                            std::to_string(config.port) + ": " + err);
    }
    mysql_set_character_set(conn_->handle, "utf8mb4");
}

MySqlDatabase::~MySqlDatabase() {
    if (conn_ && conn_->handle) mysql_close(conn_->handle);
}

std::optional<Account> MySqlDatabase::findAccountByCard(const std::string& cardNumber) {
    std::lock_guard<std::mutex> lock(mutex_);
    Statement stmt(conn_->handle, (std::string(kAccountColumns) + "WHERE card_number = ?").c_str());
    stmt.execute({Param::str(cardNumber)});
    return readAccount(stmt);
}

std::optional<Account> MySqlDatabase::findAccountById(int accountId) {
    std::lock_guard<std::mutex> lock(mutex_);
    Statement stmt(conn_->handle, (std::string(kAccountColumns) + "WHERE id = ?").c_str());
    stmt.execute({Param::integer(accountId)});
    return readAccount(stmt);
}

int MySqlDatabase::registerFailedLogin(int accountId, int maxAttempts) {
    std::lock_guard<std::mutex> lock(mutex_);
    SqlTransaction txn(conn_->handle);

    Statement select(conn_->handle, "SELECT failed_attempts FROM accounts WHERE id = ? FOR UPDATE");
    select.execute({Param::integer(accountId)});
    std::vector<Column> cols = {Column(Column::Kind::Int)};
    select.bindResult(cols);
    if (!select.fetch()) throw DatabaseError("account not found");
    const int attempts = static_cast<int>(cols[0].intValue) + 1;

    Statement update(conn_->handle,
                     "UPDATE accounts SET failed_attempts = ?, is_locked = ? WHERE id = ?");
    update.execute({Param::integer(attempts), Param::integer(attempts >= maxAttempts ? 1 : 0),
                    Param::integer(accountId)});
    txn.commit();
    return attempts;
}

void MySqlDatabase::resetFailedLogins(int accountId) {
    std::lock_guard<std::mutex> lock(mutex_);
    Statement stmt(conn_->handle, "UPDATE accounts SET failed_attempts = 0 WHERE id = ?");
    stmt.execute({Param::integer(accountId)});
}

void MySqlDatabase::updatePinHash(int accountId, const std::string& pinHash) {
    std::lock_guard<std::mutex> lock(mutex_);
    Statement stmt(conn_->handle, "UPDATE accounts SET pin_hash = ? WHERE id = ?");
    stmt.execute({Param::str(pinHash), Param::integer(accountId)});
    if (stmt.affectedRows() == 0) throw DatabaseError("account not found");
}

TxnResult MySqlDatabase::deposit(int accountId, Paise amount) {
    return applyTransaction(accountId, Transaction::Type::Deposit, amount, 0);
}

TxnResult MySqlDatabase::withdraw(int accountId, Paise amount, Paise dailyLimit) {
    return applyTransaction(accountId, Transaction::Type::Withdrawal, amount, dailyLimit);
}

TxnResult MySqlDatabase::applyTransaction(int accountId, Transaction::Type type, Paise amount,
                                          Paise dailyLimit) {
    std::lock_guard<std::mutex> lock(mutex_);
    SqlTransaction txn(conn_->handle);

    // 1. Lock the account row so concurrent sessions queue up behind us.
    Statement select(conn_->handle,
                     "SELECT balance_paise, is_locked FROM accounts WHERE id = ? FOR UPDATE");
    select.execute({Param::integer(accountId)});
    std::vector<Column> acc = {Column(Column::Kind::Int), Column(Column::Kind::Int)};
    select.bindResult(acc);
    if (!select.fetch()) return {TxnStatus::AccountNotFound, std::nullopt};
    const Paise balance = acc[0].intValue;
    if (acc[1].intValue != 0) return {TxnStatus::AccountLocked, std::nullopt};

    // 2. Business checks against the locked, current values.
    Paise newBalance = balance + amount;
    if (type == Transaction::Type::Withdrawal) {
        if (amount > balance) return {TxnStatus::InsufficientFunds, std::nullopt};
        Statement today(conn_->handle,
                        "SELECT CAST(COALESCE(SUM(amount_paise), 0) AS SIGNED) FROM transactions "
                        "WHERE account_id = ? AND type = 'WITHDRAWAL' AND created_at >= CURDATE()");
        today.execute({Param::integer(accountId)});
        std::vector<Column> sum = {Column(Column::Kind::Int)};
        today.bindResult(sum);
        today.fetch();
        if (sum[0].intValue + amount > dailyLimit)
            return {TxnStatus::DailyLimitExceeded, std::nullopt};
        newBalance = balance - amount;
    }

    // 3. Update the balance and write the log row in the same transaction.
    Statement update(conn_->handle, "UPDATE accounts SET balance_paise = ? WHERE id = ?");
    update.execute({Param::integer(newBalance), Param::integer(accountId)});

    Statement insert(conn_->handle,
                     "INSERT INTO transactions (account_id, type, amount_paise, balance_after_paise) "
                     "VALUES (?, ?, ?, ?)");
    insert.execute({Param::integer(accountId), Param::str(Transaction::typeToString(type)),
                    Param::integer(amount), Param::integer(newBalance)});
    const auto txnId = static_cast<long long>(insert.insertId());

    txn.commit();
    return {TxnStatus::Ok, Transaction(txnId, accountId, type, amount, newBalance,
                                       Transaction::Clock::now())};
}

Paise MySqlDatabase::withdrawnToday(int accountId) {
    std::lock_guard<std::mutex> lock(mutex_);
    Statement stmt(conn_->handle,
                   "SELECT CAST(COALESCE(SUM(amount_paise), 0) AS SIGNED) FROM transactions "
                   "WHERE account_id = ? AND type = 'WITHDRAWAL' AND created_at >= CURDATE()");
    stmt.execute({Param::integer(accountId)});
    std::vector<Column> cols = {Column(Column::Kind::Int)};
    stmt.bindResult(cols);
    return stmt.fetch() ? cols[0].intValue : 0;
}

std::vector<Transaction> MySqlDatabase::recentTransactions(int accountId, int limit) {
    std::lock_guard<std::mutex> lock(mutex_);
    Statement stmt(conn_->handle,
                   "SELECT id, type, amount_paise, balance_after_paise, created_at "
                   "FROM transactions WHERE account_id = ? ORDER BY id DESC LIMIT ?");
    stmt.execute({Param::integer(accountId), Param::integer(limit)});
    std::vector<Column> cols = {Column(Column::Kind::Int), Column(Column::Kind::Text),
                                Column(Column::Kind::Int), Column(Column::Kind::Int),
                                Column(Column::Kind::DateTime)};
    stmt.bindResult(cols);

    std::vector<Transaction> out;
    while (stmt.fetch()) {
        const auto type = Transaction::typeFromString(cols[1].asString());
        if (!type) continue;
        out.emplace_back(cols[0].intValue, accountId, *type, cols[2].intValue, cols[3].intValue,
                         toTimePoint(cols[4].time));
    }
    return out;
}

}  // namespace atm
