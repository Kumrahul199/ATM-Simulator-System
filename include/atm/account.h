#pragma once

#include "atm/money.h"

#include <string>

namespace atm {

/// A bank account linked to one ATM card. Holds the user's details and
/// security state; it never stores the plain PIN, only its salted hash.
class Account {
public:
    Account() = default;
    Account(int id, std::string cardNumber, std::string holderName, std::string pinHash,
            Paise balance, int failedAttempts = 0, bool locked = false);

    int id() const { return id_; }
    const std::string& cardNumber() const { return cardNumber_; }
    const std::string& holderName() const { return holderName_; }
    const std::string& pinHash() const { return pinHash_; }
    Paise balance() const { return balance_; }
    int failedAttempts() const { return failedAttempts_; }
    bool isLocked() const { return locked_; }

    /// Card number with all but the last four digits hidden: "XXXX XXXX XXXX 1111".
    std::string maskedCardNumber() const;

    void setBalance(Paise balance) { balance_ = balance; }
    void setPinHash(std::string pinHash) { pinHash_ = std::move(pinHash); }
    void setFailedAttempts(int attempts) { failedAttempts_ = attempts; }
    void setLocked(bool locked) { locked_ = locked; }

private:
    int id_ = 0;
    std::string cardNumber_;
    std::string holderName_;
    std::string pinHash_;
    Paise balance_ = 0;
    int failedAttempts_ = 0;
    bool locked_ = false;
};

}  // namespace atm
