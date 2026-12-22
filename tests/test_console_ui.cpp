#include <doctest/doctest.h>

#include "atm/console_ui.h"
#include "atm/in_memory_database.h"

#include <sstream>

using namespace atm;

namespace {

std::string runScript(InMemoryDatabase& db, const std::string& script) {
    ATM machine(db);
    std::istringstream in(script);
    std::ostringstream out;
    ConsoleUI ui(machine, in, out);
    ui.run();
    return out.str();
}

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

}  // namespace

TEST_CASE("end-to-end session through the console menu") {
    InMemoryDatabase db;
    db.addAccount("4111111111111111", "Asha Verma", "1234", rupees(25'000), 1000);

    const std::string out = runScript(db,
                                      "4111 1111 1111 1111\n1234\n"  // login
                                      "1\n"                          // balance
                                      "2\n2500\n"                    // withdraw
                                      "2\n150\n"                     // rejected
                                      "3\n1000\n"                    // deposit
                                      "4\n"                          // mini statement
                                      "9\n"                          // invalid option
                                      "6\n"                          // logout
                                      "q\n");

    CHECK(contains(out, "Welcome, Asha Verma!"));
    CHECK(contains(out, "Available balance: Rs. 25,000.00"));
    CHECK(contains(out, "Please collect your cash: Rs. 2,500.00"));
    CHECK(contains(out, "New balance: Rs. 22,500.00"));
    CHECK(contains(out, "Amount must be a multiple of Rs. 100."));
    CHECK(contains(out, "Deposited Rs. 1,000.00. New balance: Rs. 23,500.00"));
    CHECK(contains(out, "MINI STATEMENT"));
    CHECK(contains(out, "XXXX XXXX XXXX 1111"));
    CHECK(contains(out, "Invalid option"));
    CHECK(contains(out, "You have been logged out"));
    CHECK(contains(out, "Goodbye"));
}

TEST_CASE("console reports wrong PINs and the lockout") {
    InMemoryDatabase db;
    db.addAccount("4111111111111111", "Asha Verma", "1234", rupees(25'000), 1000);

    const std::string out =
        runScript(db, "4111111111111111\n1111\n4111111111111111\n2222\n4111111111111111\n3333\n"
                      "4111111111111111\n1234\nq\n");

    CHECK(contains(out, "2 attempts left"));
    CHECK(contains(out, "1 attempt left"));
    CHECK(contains(out, "This card has been blocked"));
    CHECK_FALSE(contains(out, "Welcome, Asha Verma!"));
}

TEST_CASE("console handles non-numeric amounts and end of input") {
    InMemoryDatabase db;
    db.addAccount("4111111111111111", "Asha Verma", "1234", rupees(1'000), 1000);
    const std::string out = runScript(db, "4111111111111111\n1234\n2\nabc\n");  // input ends
    CHECK(contains(out, "Please enter an amount greater than zero."));
    CHECK(contains(out, "Goodbye"));
}
