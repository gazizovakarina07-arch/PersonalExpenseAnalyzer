#pragma once
#include "personal_expense/application/AppState.h"
#include "personal_expense/application/Storage.h"
#include <string>

namespace personal_expense::application
{
class BudgetEditor
{
public:
    // Точный разбор рублей: 10000, 10000.50, 10000,50; результат в копейках.
    static std::int64_t parseLimit(const std::string& text);
    static void setBudget(AppState& state, domain::Budget budget, Storage& storage);
    static void removeBudget(AppState& state, std::size_t index, Storage& storage);
};
}
