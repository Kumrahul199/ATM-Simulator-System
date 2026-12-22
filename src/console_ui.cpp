#include "atm/console_ui.h"

#include <cctype>
#include <iostream>
#include <limits>

#ifndef _WIN32
#include <termios.h>
#include <unistd.h>
#endif

namespace atm {
namespace {

std::string trim(const std::string& s) {
    const auto begin = s.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos) return {};
    const auto end = s.find_last_not_of(" \t\r\n");
    return s.substr(begin, end - begin + 1);
}

const char* describe(OperationStatus s) {
    switch (s) {
        case OperationStatus::Ok: return "Done.";
        case OperationStatus::NotLoggedIn: return "Session expired. Please log in again.";
        case OperationStatus::InvalidAmount: return "Please enter an amount greater than zero.";
        case OperationStatus::NotMultipleOfDenomination:
            return "Amount must be a multiple of Rs. 100.";
        case OperationStatus::InsufficientFunds: return "Insufficient funds.";
        case OperationStatus::DailyLimitExceeded: return "Daily withdrawal limit exceeded.";
        case OperationStatus::ExceedsDepositLimit:
            return "Amount exceeds the per-transaction deposit limit.";
        case OperationStatus::AccountLocked: return "This card is blocked.";
        case OperationStatus::WrongPin: return "Incorrect PIN.";
        case OperationStatus::InvalidPinFormat: return "A PIN must be exactly 4 digits.";
    }
    return "Unknown error.";
}

}  // namespace

ConsoleUI::ConsoleUI(ATM& atm, std::istream& in, std::ostream& out, std::string bankName)
    : atm_(atm), in_(in), out_(out), bankName_(std::move(bankName)) {
#ifndef _WIN32
    interactiveTerminal_ = (&in_ == &std::cin) && isatty(STDIN_FILENO);
#else
    interactiveTerminal_ = false;
#endif
}

void ConsoleUI::printBanner() {
    out_ << "\n==============================================\n"
         << "       Welcome to " << bankName_ << " ATM\n"
         << "==============================================\n";
}

void ConsoleUI::run() {
    while (true) {
        printBanner();
        if (!loginFlow()) break;
        sessionMenu();
    }
    out_ << "\nThank you for banking with " << bankName_ << ". Goodbye!\n";
}

std::optional<std::string> ConsoleUI::readLine(const std::string& prompt) {
    out_ << prompt << std::flush;
    std::string line;
    if (!std::getline(in_, line)) return std::nullopt;
    return trim(line);
}

std::optional<std::string> ConsoleUI::readPin(const std::string& prompt) {
#ifndef _WIN32
    if (interactiveTerminal_) {
        out_ << prompt << std::flush;
        termios original{};
        tcgetattr(STDIN_FILENO, &original);
        termios raw = original;
        raw.c_lflag &= ~static_cast<tcflag_t>(ECHO | ICANON);
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);

        std::string pin;
        bool ok = true;
        while (true) {
            char c = 0;
            if (read(STDIN_FILENO, &c, 1) != 1) { ok = false; break; }
            if (c == '\n' || c == '\r') break;
            if (c == 127 || c == '\b') {  // backspace
                if (!pin.empty()) { pin.pop_back(); out_ << "\b \b" << std::flush; }
            } else if (std::isdigit(static_cast<unsigned char>(c)) && pin.size() < 8) {
                pin.push_back(c);
                out_ << '*' << std::flush;
            }
        }
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &original);
        out_ << '\n';
        if (!ok) return std::nullopt;
        return pin;
    }
#endif
    return readLine(prompt);  // piped input (tests, scripted demo): no masking
}

std::optional<Paise> ConsoleUI::readAmount(const std::string& prompt) {
    auto line = readLine(prompt);
    if (!line) return std::nullopt;
    if (line->empty() || line->size() > 9) return Paise{-1};
    for (char c : *line)
        if (!std::isdigit(static_cast<unsigned char>(c))) return Paise{-1};
    return rupees(std::stoll(*line));
}

bool ConsoleUI::loginFlow() {
    while (true) {
        auto card = readLine("Enter card number (or 'q' to quit): ");
        if (!card || *card == "q" || *card == "Q") return false;
        if (card->empty()) continue;

        auto pin = readPin("Enter 4-digit PIN: ");
        if (!pin) return false;

        const LoginResult result = atm_.login(*card, *pin);
        switch (result.status) {
            case LoginStatus::Success: {
                auto account = atm_.currentAccount();
                out_ << "\nLogin successful. Welcome, " << account->holderName() << "!\n";
                return true;
            }
            case LoginStatus::InvalidCredentials:
                out_ << "Invalid card number or PIN.\n\n";
                break;
            case LoginStatus::InvalidPinFormat:
                out_ << "A PIN must be exactly 4 digits.\n\n";
                break;
            case LoginStatus::WrongPin:
                out_ << "Incorrect PIN. " << result.attemptsRemaining << " attempt"
                     << (result.attemptsRemaining == 1 ? "" : "s")
                     << " left before the card is blocked.\n\n";
                break;
            case LoginStatus::CardLocked:
                out_ << "This card has been blocked after " << atm_.policy().maxPinAttempts
                     << " incorrect PIN attempts. Please contact your branch.\n\n";
                break;
        }
    }
}

void ConsoleUI::sessionMenu() {
    while (atm_.isLoggedIn()) {
        out_ << "\n----------------- MAIN MENU ------------------\n"
             << "  1. Balance inquiry\n"
             << "  2. Cash withdrawal\n"
             << "  3. Cash deposit\n"
             << "  4. Mini statement\n"
             << "  5. Change PIN\n"
             << "  6. Logout\n";
        auto choice = readLine("Select an option: ");
        if (!choice) { atm_.logout(); return; }

        if (*choice == "1") showBalance();
        else if (*choice == "2") withdrawFlow();
        else if (*choice == "3") depositFlow();
        else if (*choice == "4") showMiniStatement();
        else if (*choice == "5") changePinFlow();
        else if (*choice == "6") {
            atm_.logout();
            out_ << "You have been logged out. Please take your card.\n";
        } else out_ << "Invalid option. Please choose 1-6.\n";
    }
}

void ConsoleUI::showBalance() {
    const auto r = atm_.balanceInquiry();
    if (r.status != OperationStatus::Ok) { out_ << describe(r.status) << '\n'; return; }
    out_ << "Available balance: " << formatMoney(r.balance) << '\n';
}

void ConsoleUI::withdrawFlow() {
    out_ << "Remaining daily withdrawal limit: " << formatMoney(atm_.remainingDailyLimit())
         << '\n';
    auto amount = readAmount("Enter amount to withdraw (multiples of 100): Rs. ");
    if (!amount) return;
    const auto r = atm_.withdraw(*amount);
    if (r.status != OperationStatus::Ok) {
        out_ << describe(r.status) << '\n';
        return;
    }
    out_ << "Please collect your cash: " << formatMoney(*amount) << '\n'
         << "New balance: " << formatMoney(r.balance) << '\n';
}

void ConsoleUI::depositFlow() {
    auto amount = readAmount("Enter amount to deposit: Rs. ");
    if (!amount) return;
    const auto r = atm_.deposit(*amount);
    if (r.status != OperationStatus::Ok) {
        out_ << describe(r.status) << '\n';
        return;
    }
    out_ << "Deposited " << formatMoney(*amount) << ". New balance: " << formatMoney(r.balance)
         << '\n';
}

void ConsoleUI::showMiniStatement() {
    const auto account = atm_.currentAccount();
    if (!account) return;
    const auto txns = atm_.miniStatement();
    out_ << "\n--------------- MINI STATEMENT ---------------\n"
         << "Card: " << account->maskedCardNumber() << "   " << account->holderName() << '\n';
    if (txns.empty()) out_ << "No transactions yet.\n";
    for (const auto& t : txns) out_ << t.toStatementLine() << '\n';
    out_ << "Available balance: " << formatMoney(account->balance()) << '\n';
}

void ConsoleUI::changePinFlow() {
    auto current = readPin("Enter current PIN: ");
    if (!current) return;
    auto fresh = readPin("Enter new 4-digit PIN: ");
    if (!fresh) return;
    auto confirm = readPin("Re-enter new PIN: ");
    if (!confirm) return;
    if (*fresh != *confirm) { out_ << "PINs do not match. PIN not changed.\n"; return; }
    const auto r = atm_.changePin(*current, *fresh);
    if (r.status != OperationStatus::Ok) { out_ << describe(r.status) << '\n'; return; }
    out_ << "PIN changed successfully.\n";
}

}  // namespace atm
