#include <doctest/doctest.h>

#include "atm/account.h"
#include "atm/money.h"
#include "atm/transaction.h"

using namespace atm;

TEST_CASE("formatMoney uses Indian digit grouping and two decimals") {
    CHECK(formatMoney(0) == "Rs. 0.00");
    CHECK(formatMoney(5) == "Rs. 0.05");
    CHECK(formatMoney(rupees(100)) == "Rs. 100.00");
    CHECK(formatMoney(rupees(1'000)) == "Rs. 1,000.00");
    CHECK(formatMoney(rupees(25'000)) == "Rs. 25,000.00");
    CHECK(formatMoney(rupees(1'20'000)) == "Rs. 1,20,000.00");
    CHECK(formatMoney(rupees(1'23'45'678) + 90) == "Rs. 1,23,45,678.90");
    CHECK(formatMoney(-rupees(500)) == "-Rs. 500.00");
}

TEST_CASE("Account masks the card number") {
    Account a(1, "4111111111111111", "Asha Verma", "hash", rupees(10));
    CHECK(a.maskedCardNumber() == "XXXX XXXX XXXX 1111");
    CHECK(a.holderName() == "Asha Verma");
    CHECK_FALSE(a.isLocked());
    CHECK(a.failedAttempts() == 0);
}

TEST_CASE("Transaction type round trip and statement line") {
    CHECK(Transaction::typeToString(Transaction::Type::Deposit) == "DEPOSIT");
    CHECK(Transaction::typeFromString("WITHDRAWAL") == Transaction::Type::Withdrawal);
    CHECK_FALSE(Transaction::typeFromString("REFUND").has_value());

    Transaction t(7, 1, Transaction::Type::Withdrawal, rupees(2'000), rupees(23'000),
                  Transaction::Clock::now());
    const std::string line = t.toStatementLine();
    CHECK(line.find("WITHDRAWAL") != std::string::npos);
    CHECK(line.find("-Rs. 2,000.00") != std::string::npos);
    CHECK(line.find("bal Rs. 23,000.00") != std::string::npos);
    CHECK(t.formattedTimestamp().size() == 19);  // YYYY-MM-DD HH:MM:SS
}
