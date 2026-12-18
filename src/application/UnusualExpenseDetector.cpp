#include "personal_expense/application/UnusualExpenseDetector.h"
#include <algorithm>
#include <map>
#include <string>

namespace personal_expense::application
{
namespace
{
// Работает и для INT64_MIN: не отрицаем его в знаковом типе.
std::uint64_t magnitude(std::int64_t value)
{ return static_cast<std::uint64_t>(-(value + 1)) + 1; }
}
UnusualExpenseReport UnusualExpenseDetector::analyze(
    const std::vector<domain::Transaction>& transactions, int year, int month) const
{
    const domain::Date valid(year, month, 1);
    std::map<std::string, std::vector<std::uint64_t>> groups; // Суммы расходов выбранного месяца по категориям для сравнения с медианой.
    auto selected = [&](const auto& t) {
        return t.isExpense() && t.date().year() == year && t.date().month() == month;
    };
    for (const auto& t : transactions)
        if (selected(t) && t.hasCategory()) groups[t.category()->name()].push_back(magnitude(t.amountCents()));
    for (auto& entry : groups) std::sort(entry.second.begin(), entry.second.end()); // Медиана определяется по середине отсортированных сумм.
    UnusualExpenseReport result;
    for (std::size_t i = 0; i < transactions.size(); ++i)
    {
        const auto& t = transactions[i];
        if (!selected(t)) continue;
        const auto amount = magnitude(t.amountCents());
        UnusualExpense finding{i, amount > thresholdCents, false, 0, false}; // Проверяет строгое превышение порога; i указывает исходную операцию.
        if (!t.hasCategory()) ++result.withoutCategory;
        else
        {
            const auto& values = groups.at(t.category()->name());
            if (values.size() < 6) ++result.insufficientHistory; // Для медианы нужно хотя бы пять других покупок, кроме проверяемой.
            else
            {
                // Исключаем именно одну проверяемую покупку, даже при одинаковых суммах.
                const auto removed = static_cast<std::size_t>(std::lower_bound(values.begin(), values.end(), amount) - values.begin());
                const auto n = values.size() - 1;
                auto other = [&](std::size_t index) { return values[index + (index >= removed ? 1 : 0)]; };
                const auto low = other((n - 1) / 2), high = other(n / 2);
                finding.medianCents = low + (high - low) / 2; // При чётном числе остальных покупок берёт среднее двух центральных сумм.
                finding.medianHalfCent = (high - low) % 2 != 0;
                const auto median = finding.medianCents;
                // Деление вместо умножения медианы исключает переполнение.
                const bool triple = amount / 3 > median || (amount / 3 == median
                    && amount % 3 > (finding.medianHalfCent ? 1u : 0u));
                const bool difference = amount >= median
                    && amount - median >= 100000u + (finding.medianHalfCent ? 1u : 0u);
                finding.aboveCategoryMedian = triple && difference; // Требует и превышение медианы более чем втрое, и разницу минимум 1000 рублей.
            }
        }
        if (finding.aboveThreshold || finding.aboveCategoryMedian) result.expenses.push_back(finding); // Добавляет предупреждение; это не доказательство ошибки и не удаление операции.
    }
    return result;
}
}
