#pragma once

#include "atm/atm.h"

#include <iosfwd>
#include <optional>
#include <string>

namespace atm {

/// Text-menu front end. Reads from `in`, writes to `out`; when `in` is the
/// real terminal, PIN entry is masked with '*'.
class ConsoleUI {
public:
    ConsoleUI(ATM& atm, std::istream& in, std::ostream& out, std::string bankName = "CLI Bank");

    /// Runs until the user quits at the card prompt (or input ends).
    void run();

private:
    bool loginFlow();     // false = user asked to quit
    void sessionMenu();
    void showBalance();
    void withdrawFlow();
    void depositFlow();
    void showMiniStatement();
    void changePinFlow();

    std::optional<std::string> readLine(const std::string& prompt);
    std::optional<std::string> readPin(const std::string& prompt);
    std::optional<Paise> readAmount(const std::string& prompt);
    void printBanner();

    ATM& atm_;
    std::istream& in_;
    std::ostream& out_;
    std::string bankName_;
    bool interactiveTerminal_;
};

}  // namespace atm
