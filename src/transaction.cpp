#include "atm/transaction.h"

#include <ctime>
#include <iomanip>
#include <sstream>

namespace atm {

Transaction::Transaction(long long id, int accountId, Type type, Paise amount, Paise balanceAfter,
                         Clock::time_point timestamp)
    : id_(id),
      accountId_(accountId),
      type_(type),
      amount_(amount),
      balanceAfter_(balanceAfter),
      timestamp_(timestamp) {}

std::string Transaction::formattedTimestamp() const {
    const std::time_t t = Clock::to_time_t(timestamp_);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    std::ostringstream os;
    os << std::put_time(&local, "%Y-%m-%d %H:%M:%S");
    return os.str();
}

std::string Transaction::toStatementLine() const {
    std::ostringstream os;
    const std::string signedAmount =
        (type_ == Type::Withdrawal ? "-" : "+") + formatMoney(amount_);
    os << formattedTimestamp() << "  " << std::left << std::setw(10) << typeToString(type_) << "  "
       << std::right << std::setw(16) << signedAmount << "   bal " << formatMoney(balanceAfter_);
    return os.str();
}

std::string Transaction::typeToString(Type type) {
    return type == Type::Deposit ? "DEPOSIT" : "WITHDRAWAL";
}

std::optional<Transaction::Type> Transaction::typeFromString(const std::string& s) {
    if (s == "DEPOSIT") return Type::Deposit;
    if (s == "WITHDRAWAL") return Type::Withdrawal;
    return std::nullopt;
}

}  // namespace atm
