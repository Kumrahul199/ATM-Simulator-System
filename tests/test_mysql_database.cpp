// Integration tests for MySqlDatabase. They need a running MySQL server with
// sql/schema.sql loaded and connection settings in ATM_DB_* environment
// variables; without ATM_DB_USER they are skipped.
#include <doctest/doctest.h>

#include "atm/atm.h"
#include "atm/mysql_database.h"
#include "atm/pin_hasher.h"

#include <mysql.h>

#include <cstdlib>
#include <string>

using namespace atm;

namespace {

constexpr const char* kTestCard = "4999000000000001";

bool mysqlConfigured() { return std::getenv("ATM_DB_USER") != nullptr; }

DbConfig configFromEnv() {
    DbConfig c;
    c.loadFromEnvironment();
    return c;
}

/// Raw connection used only to create / remove the fixture account.
class AdminConnection {
public:
    AdminConnection() : conn_(mysql_init(nullptr)) {
        const DbConfig c = configFromEnv();
        REQUIRE(mysql_real_connect(conn_, c.host.c_str(), c.user.c_str(), c.password.c_str(),
                                   c.database.c_str(), c.port, nullptr, 0) != nullptr);
    }
    ~AdminConnection() { mysql_close(conn_); }

    void removeTestAccount() {
        exec(std::string("DELETE t FROM transactions t JOIN accounts a ON a.id = t.account_id "
                         "WHERE a.card_number = '") + kTestCard + "'");
        exec(std::string("DELETE FROM accounts WHERE card_number = '") + kTestCard + "'");
    }

    void createTestAccount(const std::string& pinHash, Paise balance) {
        removeTestAccount();
        // Fixed test data built by the test itself (no external input).
        exec(std::string("INSERT INTO accounts (card_number, holder_name, pin_hash, balance_paise) "
                         "VALUES ('") + kTestCard + "', 'Integration Test', '" + pinHash + "', " +
             std::to_string(balance) + ")");
    }

private:
    void exec(const std::string& sql) {
        INFO(mysql_error(conn_));
        REQUIRE(mysql_query(conn_, sql.c_str()) == 0);
    }
    MYSQL* conn_;
};

}  // namespace

TEST_CASE("MySQL: full ATM flow against a real database") {
    if (!mysqlConfigured()) {
        MESSAGE("ATM_DB_USER not set; skipping MySQL integration tests");
        return;
    }
    AdminConnection admin;
    admin.createTestAccount(security::PinHasher::hash("1357", 1000), rupees(10'000));

    MySqlDatabase db(configFromEnv());
    ATM atm(db);

    SUBCASE("login, deposit, withdraw and statement") {
        REQUIRE(atm.login(kTestCard, "1357").status == LoginStatus::Success);
        CHECK(atm.balanceInquiry().balance == rupees(10'000));

        auto d = atm.deposit(rupees(2'500));
        REQUIRE(d.status == OperationStatus::Ok);
        CHECK(d.balance == rupees(12'500));
        CHECK(d.transaction->id() > 0);

        CHECK(atm.withdraw(rupees(150)).status == OperationStatus::NotMultipleOfDenomination);
        CHECK(atm.withdraw(rupees(50'000)).status == OperationStatus::InsufficientFunds);
        auto w = atm.withdraw(rupees(2'000));
        REQUIRE(w.status == OperationStatus::Ok);
        CHECK(w.balance == rupees(10'500));
        CHECK(atm.remainingDailyLimit() == rupees(18'000));

        // The balance really is persisted.
        CHECK(db.findAccountByCard(kTestCard)->balance() == rupees(10'500));

        const auto statement = atm.miniStatement();
        REQUIRE(statement.size() == 2);
        CHECK(statement[0].type() == Transaction::Type::Withdrawal);
        CHECK(statement[0].amount() == rupees(2'000));
        CHECK(statement[0].balanceAfter() == rupees(10'500));
        CHECK(statement[1].type() == Transaction::Type::Deposit);
        CHECK(statement[0].formattedTimestamp().size() == 19);
    }

    SUBCASE("daily limit is enforced from the transactions table") {
        REQUIRE(atm.login(kTestCard, "1357").status == LoginStatus::Success);
        atm.deposit(rupees(20'000));
        CHECK(atm.withdraw(rupees(15'000)).status == OperationStatus::Ok);
        CHECK(atm.withdraw(rupees(6'000)).status == OperationStatus::DailyLimitExceeded);
        CHECK(atm.withdraw(rupees(5'000)).status == OperationStatus::Ok);
        CHECK(atm.remainingDailyLimit() == 0);
    }

    SUBCASE("three wrong PINs lock the card in the database") {
        CHECK(atm.login(kTestCard, "0000").status == LoginStatus::WrongPin);
        CHECK(atm.login(kTestCard, "0000").status == LoginStatus::WrongPin);
        CHECK(atm.login(kTestCard, "0000").status == LoginStatus::CardLocked);
        CHECK(atm.login(kTestCard, "1357").status == LoginStatus::CardLocked);
        const auto acc = db.findAccountByCard(kTestCard);
        CHECK(acc->isLocked());
        CHECK(acc->failedAttempts() == 3);
    }

    SUBCASE("PIN change is persisted as a new salted hash") {
        REQUIRE(atm.login(kTestCard, "1357").status == LoginStatus::Success);
        const std::string before = db.findAccountByCard(kTestCard)->pinHash();
        CHECK(atm.changePin("1357", "2468").status == OperationStatus::Ok);
        atm.logout();
        CHECK(db.findAccountByCard(kTestCard)->pinHash() != before);
        CHECK(atm.login(kTestCard, "2468").status == LoginStatus::Success);
    }

    SUBCASE("SQL injection attempts are treated as plain data") {
        CHECK(atm.login("4999000000000001' OR '1'='1", "1357").status ==
              LoginStatus::InvalidCredentials);
        CHECK_FALSE(db.findAccountByCard("' OR '1'='1"));
        CHECK_FALSE(db.findAccountByCard("4999000000000001' -- "));
    }

    admin.removeTestAccount();
}
