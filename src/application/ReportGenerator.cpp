#include "personal_expense/application/ReportGenerator.h"
#include <limits>
#include <stdexcept>

namespace personal_expense::application
{
namespace
{
void addChecked(std::int64_t& total, std::int64_t amount)
{
    // Проверяем ДО сложения; оба числа неотрицательны.
    if (amount > std::numeric_limits<std::int64_t>::max() - total)
        throw std::overflow_error("Итог отчёта превышает диапазон денежных сумм");
    total += amount; // После проверки увеличивает поле отчёта, переданное по ссылке.
}
void addCategory(CategoryTotals& totals, const domain::Transaction& transaction,
    std::int64_t amount)
{
    if (transaction.hasCategory())
        addChecked(totals.named[transaction.category()->name()], amount); // Находит сумму по имени категории; новый ключ map начинается с нуля.
    else
    {
        addChecked(totals.uncategorized, amount); // Отсутствие категории не исключает деньги из отчёта.
        ++totals.uncategorizedCount;
    }
}
}
Report ReportGenerator::generate(
    const std::vector<domain::Transaction>& transactions, int year, int month) const
{
    const domain::Date firstDay(year, month, 1); // Проверка периода.
    Report report{firstDay.year(), firstDay.month()};
    for (const auto& transaction : transactions) // Перебирает объекты в памяти; CSV и SQLite здесь не читаются.
    {
        if (transaction.date().year() != year || transaction.date().month() != month) // Следующий continue пропускает чужой месяц или год.
            continue;
        ++report.transactionCount; // Считает только операцию, прошедшую отбор по периоду.
        const auto amount = transaction.amountCents();
        if (transaction.isIncome())
        {
            addChecked(report.income, amount); // Накапливает общий доход с защитой от переполнения.
            addCategory(report.incomeCategories, transaction, amount); // Отдельно группирует ту же сумму по категории дохода.
        }
        else
        {
            // INT64_MIN нельзя безопасно отрицать.
            if (amount == std::numeric_limits<std::int64_t>::min())
                throw std::overflow_error("Расход слишком велик для положительного итога отчёта");
            addChecked(report.expenses, -amount); // Отрицательная покупка превращается в положительную величину расходов.
            addCategory(report.expenseCategories, transaction, -amount); // Увеличивает сумму расходной категории или итог без категории.
        }
    }
    // Разность двух чисел из [0, INT64_MAX] всегда представима.
    report.difference = report.income - report.expenses; // Начальный остаток счёта в этом расчёте не участвует.
    return report; // Передаёт готовые итоги вызывающей стороне, например OverviewPage.cpp; сам ничего не рисует.
}
}
