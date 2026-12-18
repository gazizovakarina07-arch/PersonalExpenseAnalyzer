#include "personal_expense/application/BudgetEditor.h"
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

namespace personal_expense::application
{
std::int64_t BudgetEditor::parseLimit(const std::string& text)
{
    const auto separator = text.find_first_of(".,"); // Ввод лимита допускает точку или запятую; это отдельный формат, не разбор CSV.
    const auto wholeLength = separator == std::string::npos ? text.size() : separator;
    const auto fractionLength = separator == std::string::npos ? 0 : text.size() - separator - 1;
    if (wholeLength == 0 || (separator != std::string::npos && (fractionLength == 0 || fractionLength > 2)))
        throw std::invalid_argument("Введите положительную сумму в рублях, например 10000 или 10000,50");
    std::string digits = text.substr(0, wholeLength);
    if (separator != std::string::npos) digits += text.substr(separator + 1);
    digits.append(2 - fractionLength, '0'); // Дополняет до копеек: 100 рублей → 10000 копеек, 100,5 → 10050.
    std::int64_t cents = 0;
    for (const char c : digits)
    {
        if (c < '0' || c > '9') throw std::invalid_argument("Сумма должна содержать цифры без знака и пробелов");
        if (cents > (std::numeric_limits<std::int64_t>::max() - (c - '0')) / 10)
            throw std::invalid_argument("Лимит слишком велик");
        cents = cents * 10 + (c - '0');
    }
    if (cents == 0) throw std::invalid_argument("Лимит должен быть больше нуля");
    return cents;
}

void BudgetEditor::setBudget(AppState& state, domain::Budget budget, Storage& storage)
{
    AppState next = state;
    const auto found = std::find_if(next.budgets.begin(), next.budgets.end(), [&](const auto& current) {
        return current.year() == budget.year() && current.month() == budget.month()
            && current.category().name() == budget.category().name();
    });
    if (found == next.budgets.end()) next.budgets.push_back(std::move(budget)); // Бюджет новой категории и месяца добавляется в список.
    else found->setLimitCents(budget.limitCents()); // У существующего меняется только лимит через проверяющий метод Budget.cpp.
    storage.save(next);
    state = std::move(next);
}

void BudgetEditor::removeBudget(AppState& state, std::size_t index, Storage& storage)
{
    if (index >= state.budgets.size()) throw std::invalid_argument("Бюджет не найден");
    AppState next = state;
    next.budgets.erase(next.budgets.begin() + static_cast<std::ptrdiff_t>(index));
    storage.save(next);
    state = std::move(next);
}
}
