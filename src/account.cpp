#include "atm/account.h"

#include <utility>

namespace atm {

Account::Account(int id, std::string cardNumber, std::string holderName, std::string pinHash,
                 Paise balance, int failedAttempts, bool locked)
    : id_(id),
      cardNumber_(std::move(cardNumber)),
      holderName_(std::move(holderName)),
      pinHash_(std::move(pinHash)),
      balance_(balance),
      failedAttempts_(failedAttempts),
      locked_(locked) {}

std::string Account::maskedCardNumber() const {
    const std::string last4 =
        cardNumber_.size() >= 4 ? cardNumber_.substr(cardNumber_.size() - 4) : cardNumber_;
    return "XXXX XXXX XXXX " + last4;
}

}  // namespace atm
