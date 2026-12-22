#include <doctest/doctest.h>

#include "atm/atm.h"
#include "atm/in_memory_database.h"

using namespace atm;

namespace {

struct Fixture {
    InMemoryDatabase db;
    int aliceId = db.addAccount("4111111111111111", "Alice", "1234", rupees(25'000), 1000);
    int bobId = db.addAccount("4222222222222222", "Bob", "4321", rupees(500), 1000);
    ATM atm{db};
};

}  // namespace

TEST_CASE_FIXTURE(Fixture, "card numbers are normalised") {
    CHECK(ATM::normalizeCardNumber("4111 1111 1111 1111") == "4111111111111111");
    CHECK(ATM::normalizeCardNumber("4111-1111-1111-1111") == "4111111111111111");
    CHECK(ATM::normalizeCardNumber("4111x111") == "");
    CHECK(ATM::normalizeCardNumber("123") == "");
}

TEST_CASE_FIXTURE(Fixture, "successful login opens a session") {
    const auto r = atm.login("4111 1111 1111 1111", "1234");
    CHECK(r.status == LoginStatus::Success);
    CHECK(atm.isLoggedIn());
    CHECK(atm.currentAccount()->holderName() == "Alice");
    atm.logout();
    CHECK_FALSE(atm.isLoggedIn());
    CHECK(atm.balanceInquiry().status == OperationStatus::NotLoggedIn);
}

TEST_CASE_FIXTURE(Fixture, "unknown card and malformed input are rejected") {
    CHECK(atm.login("4999999999999999", "1234").status == LoginStatus::InvalidCredentials);
    CHECK(atm.login("not a card", "1234").status == LoginStatus::InvalidCredentials);
    CHECK(atm.login("4111111111111111", "12").status == LoginStatus::InvalidPinFormat);
    CHECK(db.findAccountById(aliceId)->failedAttempts() == 0);  // format errors don't count
    CHECK_FALSE(atm.isLoggedIn());
}

TEST_CASE_FIXTURE(Fixture, "card locks after three wrong PINs") {
    auto r1 = atm.login("4111111111111111", "0000");
    CHECK(r1.status == LoginStatus::WrongPin);
    CHECK(r1.attemptsRemaining == 2);
    auto r2 = atm.login("4111111111111111", "0000");
    CHECK(r2.attemptsRemaining == 1);
    CHECK(atm.login("4111111111111111", "0000").status == LoginStatus::CardLocked);

    // Even the right PIN no longer works.
    CHECK(atm.login("4111111111111111", "1234").status == LoginStatus::CardLocked);
    CHECK_FALSE(atm.isLoggedIn());
    CHECK(db.findAccountById(aliceId)->isLocked());

    // Other cards are unaffected.
    CHECK(atm.login("4222222222222222", "4321").status == LoginStatus::Success);
}

TEST_CASE_FIXTURE(Fixture, "a correct PIN resets the failed-attempt counter") {
    atm.login("4111111111111111", "0000");
    atm.login("4111111111111111", "0000");
    REQUIRE(atm.login("4111111111111111", "1234").status == LoginStatus::Success);
    CHECK(db.findAccountById(aliceId)->failedAttempts() == 0);
    atm.logout();
    CHECK(atm.login("4111111111111111", "0000").attemptsRemaining == 2);
}

TEST_CASE_FIXTURE(Fixture, "balance inquiry") {
    atm.login("4111111111111111", "1234");
    const auto r = atm.balanceInquiry();
    CHECK(r.status == OperationStatus::Ok);
    CHECK(r.balance == rupees(25'000));
}

TEST_CASE_FIXTURE(Fixture, "withdrawal rules") {
    atm.login("4111111111111111", "1234");

    CHECK(atm.withdraw(0).status == OperationStatus::InvalidAmount);
    CHECK(atm.withdraw(-rupees(100)).status == OperationStatus::InvalidAmount);
    CHECK(atm.withdraw(rupees(150)).status == OperationStatus::NotMultipleOfDenomination);
    CHECK(atm.withdraw(rupees(30'000)).status == OperationStatus::InsufficientFunds);

    const auto ok = atm.withdraw(rupees(2'000));
    CHECK(ok.status == OperationStatus::Ok);
    CHECK(ok.balance == rupees(23'000));
    REQUIRE(ok.transaction);
    CHECK(ok.transaction->type() == Transaction::Type::Withdrawal);
    CHECK(atm.remainingDailyLimit() == rupees(18'000));
}

TEST_CASE_FIXTURE(Fixture, "daily withdrawal limit is enforced across transactions") {
    atm.login("4111111111111111", "1234");
    CHECK(atm.withdraw(rupees(15'000)).status == OperationStatus::Ok);
    CHECK(atm.withdraw(rupees(5'100)).status == OperationStatus::DailyLimitExceeded);
    CHECK(atm.withdraw(rupees(5'000)).status == OperationStatus::Ok);
    CHECK(atm.remainingDailyLimit() == 0);
    CHECK(atm.withdraw(rupees(100)).status == OperationStatus::DailyLimitExceeded);
    CHECK(atm.balanceInquiry().balance == rupees(5'000));
}

TEST_CASE_FIXTURE(Fixture, "custom policy is respected") {
    AtmPolicy policy;
    policy.dailyWithdrawalLimit = rupees(1'000);
    policy.withdrawalMultiple = rupees(500);
    ATM strict(db, policy);
    strict.login("4111111111111111", "1234");
    CHECK(strict.withdraw(rupees(100)).status == OperationStatus::NotMultipleOfDenomination);
    CHECK(strict.withdraw(rupees(1'500)).status == OperationStatus::DailyLimitExceeded);
    CHECK(strict.withdraw(rupees(1'000)).status == OperationStatus::Ok);
}

TEST_CASE_FIXTURE(Fixture, "deposit rules") {
    atm.login("4222222222222222", "4321");
    CHECK(atm.deposit(0).status == OperationStatus::InvalidAmount);
    CHECK(atm.deposit(rupees(2'00'001)).status == OperationStatus::ExceedsDepositLimit);

    const auto ok = atm.deposit(rupees(750));
    CHECK(ok.status == OperationStatus::Ok);
    CHECK(ok.balance == rupees(1'250));
    CHECK(atm.balanceInquiry().balance == rupees(1'250));
}

TEST_CASE_FIXTURE(Fixture, "mini statement shows the latest five transactions, newest first") {
    atm.login("4111111111111111", "1234");
    for (int i = 1; i <= 6; ++i) atm.deposit(rupees(i * 100));
    atm.withdraw(rupees(1'000));

    const auto statement = atm.miniStatement();
    REQUIRE(statement.size() == 5);
    CHECK(statement[0].type() == Transaction::Type::Withdrawal);
    CHECK(statement[1].amount() == rupees(600));
    CHECK(statement[0].balanceAfter() == rupees(25'000 + 2'100 - 1'000));

    atm.logout();
    CHECK(atm.miniStatement().empty());
}

TEST_CASE_FIXTURE(Fixture, "transactions are isolated per account") {
    atm.login("4111111111111111", "1234");
    atm.deposit(rupees(100));
    atm.login("4222222222222222", "4321");  // login replaces the session
    CHECK(atm.currentAccount()->id() == bobId);
    CHECK(atm.miniStatement().empty());
}

TEST_CASE_FIXTURE(Fixture, "change PIN") {
    atm.login("4111111111111111", "1234");
    CHECK(atm.changePin("1234", "12").status == OperationStatus::InvalidPinFormat);
    CHECK(atm.changePin("1234", "9876").status == OperationStatus::Ok);
    atm.logout();

    CHECK(atm.login("4111111111111111", "1234").status == LoginStatus::WrongPin);
    CHECK(atm.login("4111111111111111", "9876").status == LoginStatus::Success);
}

TEST_CASE_FIXTURE(Fixture, "wrong current PIN during change counts towards lockout") {
    atm.login("4111111111111111", "1234");
    CHECK(atm.changePin("0000", "9999").status == OperationStatus::WrongPin);
    CHECK(atm.changePin("0000", "9999").status == OperationStatus::WrongPin);
    CHECK(atm.changePin("0000", "9999").status == OperationStatus::AccountLocked);
    CHECK_FALSE(atm.isLoggedIn());
    CHECK(db.findAccountById(aliceId)->isLocked());
}
