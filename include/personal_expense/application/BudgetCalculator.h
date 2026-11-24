#pragma once
#include "personal_expense/domain/Budget.h"
#include "personal_expense/domain/Transaction.h"
#include <vector>

namespace personal_expense::application
{
enum class BudgetStatus { WithinLimit, Exhausted, Exceeded };

// Результат одного расчёта, все суммы в копейках.
struct BudgetResult
{
    std::int64_t spentCents = 0;
    std::int64_t remainingCents = 0;
    std::int64_t exceededCents = 0;
    BudgetStatus status = BudgetStatus::WithinLimit;
};

class BudgetCalculator
{
public:
    // Учитывает только расходы нужной категории и периода, по всем счетам.
    // Названия категорий сравниваются точно, как в месячном отчёте.
    BudgetResult calculate(const domain::Budget& budget,
        const std::vector<domain::Transaction>& transactions) const;
};
}
