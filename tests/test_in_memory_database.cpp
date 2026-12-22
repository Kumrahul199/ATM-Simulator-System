#include <doctest/doctest.h>

#include "atm/in_memory_database.h"
#include "atm/pin_hasher.h"

using namespace atm;
using namespace std::chrono_literals;

TEST_CASE("InMemoryDatabase stores accounts with hashed PINs") {
    InMemoryDatabase db;
    const int id = db.addAccount("4000000000000002", "Test User", "1234", rupees(500), 1000);

    auto byCard = db.findAccountByCard("4000000000000002");
    REQUIRE(byCard);
    CHECK(byCard->id() == id);
    CHECK(byCard->pinHash() != "1234");
    CHECK(security::PinHasher::verify("1234", byCard->pinHash()));
    CHECK(db.findAccountById(id)->balance() == rupees(500));
    CHECK_FALSE(db.findAccountByCard("4999999999999999"));
}

TEST_CASE("deposit and withdraw update balance and write one log row each") {
    InMemoryDatabase db;
    const int id = db.addAccount("4000000000000002", "Test User", "1234", rupees(1'000), 1000);

    auto d = db.deposit(id, rupees(500));
    REQUIRE(d.status == TxnStatus::Ok);
    CHECK(d.transaction->balanceAfter() == rupees(1'500));

    auto w = db.withdraw(id, rupees(200), rupees(20'000));
    REQUIRE(w.status == TxnStatus::Ok);
    CHECK(w.transaction->balanceAfter() == rupees(1'300));

    const auto history = db.recentTransactions(id, 10);
    REQUIRE(history.size() == 2);
    CHECK(history[0].type() == Transaction::Type::Withdrawal);  // newest first
    CHECK(history[1].type() == Transaction::Type::Deposit);
}

TEST_CASE("failed withdrawals leave no trace") {
    InMemoryDatabase db;
    const int id = db.addAccount("4000000000000002", "Test User", "1234", rupees(300), 1000);

    CHECK(db.withdraw(id, rupees(400), rupees(20'000)).status == TxnStatus::InsufficientFunds);
    CHECK(db.withdraw(id, rupees(200), rupees(100)).status == TxnStatus::DailyLimitExceeded);
    CHECK(db.findAccountById(id)->balance() == rupees(300));
    CHECK(db.recentTransactions(id, 10).empty());
    CHECK(db.withdraw(99, rupees(100), rupees(100)).status == TxnStatus::AccountNotFound);
}

TEST_CASE("daily withdrawal total resets on the next day") {
    auto now = Transaction::Clock::now();
    InMemoryDatabase db([&] { return now; });
    const int id = db.addAccount("4000000000000002", "Test User", "1234", rupees(50'000), 1000);

    REQUIRE(db.withdraw(id, rupees(20'000), rupees(20'000)).status == TxnStatus::Ok);
    CHECK(db.withdrawnToday(id) == rupees(20'000));
    CHECK(db.withdraw(id, rupees(100), rupees(20'000)).status == TxnStatus::DailyLimitExceeded);

    now += 24h;
    CHECK(db.withdrawnToday(id) == 0);
    CHECK(db.withdraw(id, rupees(100), rupees(20'000)).status == TxnStatus::Ok);
}

TEST_CASE("failed logins lock the account at the limit") {
    InMemoryDatabase db;
    const int id = db.addAccount("4000000000000002", "Test User", "1234", rupees(300), 1000);

    CHECK(db.registerFailedLogin(id, 3) == 1);
    CHECK(db.registerFailedLogin(id, 3) == 2);
    CHECK_FALSE(db.findAccountById(id)->isLocked());
    db.resetFailedLogins(id);
    CHECK(db.findAccountById(id)->failedAttempts() == 0);

    db.registerFailedLogin(id, 3);
    db.registerFailedLogin(id, 3);
    CHECK(db.registerFailedLogin(id, 3) == 3);
    CHECK(db.findAccountById(id)->isLocked());
    CHECK(db.deposit(id, rupees(100)).status == TxnStatus::AccountLocked);
}

TEST_CASE("recentTransactions honours the limit") {
    InMemoryDatabase db;
    const int a = db.addAccount("4000000000000002", "A", "1234", 0, 1000);
    const int b = db.addAccount("4000000000000003", "B", "1234", 0, 1000);
    for (int i = 1; i <= 7; ++i) db.deposit(a, rupees(i * 100));
    db.deposit(b, rupees(999));

    const auto last5 = db.recentTransactions(a, 5);
    REQUIRE(last5.size() == 5);
    CHECK(last5.front().amount() == rupees(700));
    for (const auto& t : last5) CHECK(t.accountId() == a);
}
