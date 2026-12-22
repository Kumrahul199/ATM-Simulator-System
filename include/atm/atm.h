#pragma once

#include "atm/account.h"
#include "atm/database.h"
#include "atm/transaction.h"

#include <optional>
#include <string>
#include <vector>

namespace atm {

/// Business rules for the machine. Kept separate from the database and the
/// console so they can be unit-tested.
struct AtmPolicy {
    int maxPinAttempts = 3;
    Paise withdrawalMultiple = rupees(100);   // notes dispensed in Rs. 100 multiples
    Paise dailyWithdrawalLimit = rupees(20'000);
    Paise maxDepositPerTransaction = rupees(2'00'000);
    int miniStatementSize = 5;
};

enum class LoginStatus { Success, InvalidCredentials, WrongPin, CardLocked, InvalidPinFormat };

struct LoginResult {
    LoginStatus status;
    int attemptsRemaining = 0;  // meaningful for WrongPin
};

enum class OperationStatus {
    Ok,
    NotLoggedIn,
    InvalidAmount,
    NotMultipleOfDenomination,
    InsufficientFunds,
    DailyLimitExceeded,
    ExceedsDepositLimit,
    AccountLocked,
    WrongPin,
    InvalidPinFormat,
};

struct OperationResult {
    OperationStatus status;
    Paise balance = 0;                       // balance after the operation
    std::optional<Transaction> transaction = std::nullopt;  // set for successful deposits/withdrawals
};

/// The ATM: manages one customer session at a time and every operation the
/// customer can perform. All state changes go through the Database.
class ATM {
public:
    explicit ATM(Database& db, AtmPolicy policy = {});

    LoginResult login(const std::string& cardNumber, const std::string& pin);
    void logout();
    bool isLoggedIn() const { return session_.has_value(); }

    /// The logged-in account, refreshed from the database.
    std::optional<Account> currentAccount() const;

    OperationResult balanceInquiry();
    OperationResult withdraw(Paise amount);
    OperationResult deposit(Paise amount);
    std::vector<Transaction> miniStatement();
    OperationResult changePin(const std::string& currentPin, const std::string& newPin);

    /// How much more the customer may withdraw today.
    Paise remainingDailyLimit() const;

    const AtmPolicy& policy() const { return policy_; }

    /// Strips spaces/dashes; returns empty if the rest isn't 12-19 digits.
    static std::string normalizeCardNumber(const std::string& input);

private:
    Database& db_;
    AtmPolicy policy_;
    std::optional<int> session_;  // id of the logged-in account
};

}  // namespace atm
