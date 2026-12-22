#include "atm/atm.h"

#include "atm/pin_hasher.h"

#include <algorithm>
#include <cctype>

namespace atm {

using security::PinHasher;

ATM::ATM(Database& db, AtmPolicy policy) : db_(db), policy_(policy) {}

std::string ATM::normalizeCardNumber(const std::string& input) {
    std::string digits;
    for (char c : input) {
        if (c == ' ' || c == '-') continue;
        if (!std::isdigit(static_cast<unsigned char>(c))) return {};
        digits.push_back(c);
    }
    if (digits.size() < 12 || digits.size() > 19) return {};
    return digits;
}

LoginResult ATM::login(const std::string& cardNumber, const std::string& pin) {
    logout();
    const std::string card = normalizeCardNumber(cardNumber);
    if (card.empty()) return {LoginStatus::InvalidCredentials};

    auto account = db_.findAccountByCard(card);
    if (!account) return {LoginStatus::InvalidCredentials};
    if (account->isLocked()) return {LoginStatus::CardLocked};
    if (!PinHasher::isValidPinFormat(pin)) return {LoginStatus::InvalidPinFormat};

    if (!PinHasher::verify(pin, account->pinHash())) {
        const int attempts = db_.registerFailedLogin(account->id(), policy_.maxPinAttempts);
        if (attempts >= policy_.maxPinAttempts) return {LoginStatus::CardLocked};
        return {LoginStatus::WrongPin, policy_.maxPinAttempts - attempts};
    }

    db_.resetFailedLogins(account->id());
    session_ = account->id();
    return {LoginStatus::Success};
}

void ATM::logout() { session_.reset(); }

std::optional<Account> ATM::currentAccount() const {
    if (!session_) return std::nullopt;
    return db_.findAccountById(*session_);
}

OperationResult ATM::balanceInquiry() {
    auto account = currentAccount();
    if (!account) return {OperationStatus::NotLoggedIn};
    return {OperationStatus::Ok, account->balance()};
}

namespace {

OperationStatus toOperationStatus(TxnStatus s) {
    switch (s) {
        case TxnStatus::Ok: return OperationStatus::Ok;
        case TxnStatus::InsufficientFunds: return OperationStatus::InsufficientFunds;
        case TxnStatus::DailyLimitExceeded: return OperationStatus::DailyLimitExceeded;
        case TxnStatus::AccountLocked: return OperationStatus::AccountLocked;
        case TxnStatus::AccountNotFound: return OperationStatus::NotLoggedIn;
    }
    return OperationStatus::NotLoggedIn;
}

}  // namespace

OperationResult ATM::withdraw(Paise amount) {
    auto account = currentAccount();
    if (!account) return {OperationStatus::NotLoggedIn};
    if (amount <= 0) return {OperationStatus::InvalidAmount, account->balance()};
    if (amount % policy_.withdrawalMultiple != 0)
        return {OperationStatus::NotMultipleOfDenomination, account->balance()};

    // The database re-checks funds and the daily limit inside its own
    // transaction, so two sessions can't both spend the same money.
    const TxnResult r = db_.withdraw(account->id(), amount, policy_.dailyWithdrawalLimit);
    if (r.status != TxnStatus::Ok) return {toOperationStatus(r.status), account->balance()};
    return {OperationStatus::Ok, r.transaction->balanceAfter(), r.transaction};
}

OperationResult ATM::deposit(Paise amount) {
    auto account = currentAccount();
    if (!account) return {OperationStatus::NotLoggedIn};
    if (amount <= 0) return {OperationStatus::InvalidAmount, account->balance()};
    if (amount > policy_.maxDepositPerTransaction)
        return {OperationStatus::ExceedsDepositLimit, account->balance()};

    const TxnResult r = db_.deposit(account->id(), amount);
    if (r.status != TxnStatus::Ok) return {toOperationStatus(r.status), account->balance()};
    return {OperationStatus::Ok, r.transaction->balanceAfter(), r.transaction};
}

std::vector<Transaction> ATM::miniStatement() {
    if (!session_) return {};
    return db_.recentTransactions(*session_, policy_.miniStatementSize);
}

OperationResult ATM::changePin(const std::string& currentPin, const std::string& newPin) {
    auto account = currentAccount();
    if (!account) return {OperationStatus::NotLoggedIn};
    if (!PinHasher::verify(currentPin, account->pinHash())) {
        // Wrong PINs here count towards the lockout too, so a session can't
        // be used to brute-force the PIN.
        const int attempts = db_.registerFailedLogin(account->id(), policy_.maxPinAttempts);
        if (attempts >= policy_.maxPinAttempts) {
            logout();
            return {OperationStatus::AccountLocked, account->balance()};
        }
        return {OperationStatus::WrongPin, account->balance()};
    }
    db_.resetFailedLogins(account->id());
    if (!PinHasher::isValidPinFormat(newPin))
        return {OperationStatus::InvalidPinFormat, account->balance()};
    db_.updatePinHash(account->id(), PinHasher::hash(newPin));
    return {OperationStatus::Ok, account->balance()};
}

Paise ATM::remainingDailyLimit() const {
    if (!session_) return 0;
    return std::max<Paise>(0, policy_.dailyWithdrawalLimit - db_.withdrawnToday(*session_));
}

}  // namespace atm
