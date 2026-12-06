#include "personal_expense/application/OperationEditor.h"
#include "personal_expense/domain/MatchingText.h"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace personal_expense::application
{
void OperationEditor::changeCategory(AppState& state, std::size_t index,
    std::optional<domain::Category> category, Storage& storage)
{
    if (index >= state.transactions.size()) throw std::invalid_argument("Операция не найдена");
    AppState next = state;
    if (category) next.transactions[index].assignCategory(std::move(*category));
    else next.transactions[index].clearCategory();
    storage.save(next);
    state = std::move(next);
}

void OperationEditor::createExactRule(AppState& state, std::size_t index,
    domain::Category category, Storage& storage)
{
    if (index >= state.transactions.size()) throw std::invalid_argument("Операция не найдена");
    AppState next = state;
    auto& operation = next.transactions[index];
    operation.assignCategory(category); // Проверка знака до записи.
    RuleDefinition rule{RuleKind::ExactDescription, operation.description(), std::move(category)};
    rule.createRule();
    const auto normalized = domain::matchingText(rule.text);
    // Обновление того же точного правила не должно создавать противоречивые дубли.
    next.rules.erase(std::remove_if(next.rules.begin(), next.rules.end(), [&](const auto& existing) {
        return existing.kind == RuleKind::ExactDescription
            && existing.category.type() == rule.category.type()
            && domain::matchingText(existing.text) == normalized;
    }), next.rules.end());
    next.rules.insert(next.rules.begin(), std::move(rule)); // Новое точное правило имеет приоритет.
    storage.save(next);
    state = std::move(next);
}

void OperationEditor::changeRuleCategory(AppState& state, std::size_t index,
    domain::Category category, Storage& storage)
{
    if (index >= state.rules.size()) throw std::invalid_argument("Правило не найдено");
    if (category.type() != state.rules[index].category.type())
        throw std::invalid_argument("Тип категории правила нельзя изменить");
    AppState next = state;
    next.rules[index].category = std::move(category);
    next.rules[index].createRule();
    storage.save(next);
    state = std::move(next);
}

void OperationEditor::removeRule(AppState& state, std::size_t index, Storage& storage)
{
    if (index >= state.rules.size()) throw std::invalid_argument("Правило не найдено");
    AppState next = state;
    next.rules.erase(next.rules.begin() + static_cast<std::ptrdiff_t>(index));
    storage.save(next);
    state = std::move(next);
}
}
