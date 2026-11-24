#pragma once
#include "personal_expense/domain/Budget.h"
#include "personal_expense/domain/Transaction.h"
#include <istream>
#include <ostream>
#include <vector>

namespace personal_expense::presentation
{
// Управление лимитами; сохранение снимка выполняет ConsoleMenu.
class BudgetMenu
{
public:
    bool run(std::istream& input, std::ostream& output,
        const std::vector<domain::Transaction>& transactions, int year, int month, bool automaticSave = false);
    void show(std::ostream& output, const std::vector<domain::Transaction>& transactions,
        int year, int month) const;
    bool empty() const noexcept { return budgets_.empty(); }
    const std::vector<domain::Budget>& budgets() const noexcept { return budgets_; }
    void restore(const std::vector<domain::Budget>& budgets);
    bool takeChanged() noexcept { const bool value = changed_; changed_ = false; return value; }
private:
    std::vector<domain::Budget> budgets_;
    bool changed_ = false;
};
}
