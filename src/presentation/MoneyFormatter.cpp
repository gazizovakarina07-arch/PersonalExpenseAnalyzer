#include "personal_expense/presentation/MoneyFormatter.h"

namespace personal_expense::presentation
{
std::string formatMoney(std::int64_t cents)
{
    // Без double; безопасно даже для минимального int64_t.
    const auto magnitude = cents < 0
        ? static_cast<std::uint64_t>(-(cents + 1)) + 1
        : static_cast<std::uint64_t>(cents);
    std::string rubles = std::to_string(magnitude / 100);
    for (std::size_t i = rubles.size(); i > 3; i -= 3)
        rubles.insert(i - 3, " ");
    const auto remainder = magnitude % 100;
    return (cents < 0 ? "-" : "") + rubles + ','
        + (remainder < 10 ? "0" : "") + std::to_string(remainder);
}
}
