#include "personal_expense/application/BudgetCalculator.h"
#include <limits>
#include <stdexcept>

namespace personal_expense::application
{
BudgetResult BudgetCalculator::calculate(const domain::Budget& budget,
    const std::vector<domain::Transaction>& transactions) const
{
    BudgetResult result;
    for (const auto& transaction : transactions)
    {
        // Отбор выполняем до арифметики: посторонние операции не влияют на бюджет.
        if (!transaction.isExpense() || !transaction.hasCategory()
            || transaction.date().year() != budget.year()
            || transaction.date().month() != budget.month()
            || transaction.category()->type() != budget.category().type()
            || transaction.category()->name() != budget.category().name()) continue; // Остаются расходы нужного месяца с назначенной категорией бюджета, по всем счетам.

        const auto amount = transaction.amountCents();
        // Отрицание INT64_MIN не помещается в int64_t.
        if (amount == std::numeric_limits<std::int64_t>::min())
            throw std::overflow_error("Расход слишком велик для расчёта бюджета");
        const auto expense = -amount; // Превращает отрицательную сумму покупки в положительную величину расходов.
        if (expense > std::numeric_limits<std::int64_t>::max() - result.spentCents)
            throw std::overflow_error("Сумма расходов бюджета превышает допустимый диапазон");
        result.spentCents += expense; // Прибавляет подходящую покупку после проверки переполнения.
    }

    // Оба значения неотрицательны. Вычитаем меньшее из большего без переполнения.
    if (result.spentCents < budget.limitCents())
        result.remainingCents = budget.limitCents() - result.spentCents; // Показывает ещё доступную часть лимита.
    else if (result.spentCents == budget.limitCents())
        result.status = BudgetStatus::Exhausted;
    else
    {
        result.status = BudgetStatus::Exceeded;
        result.exceededCents = result.spentCents - budget.limitCents(); // Показывает, на сколько расходы превысили лимит.
    }
    return result;
}
}
