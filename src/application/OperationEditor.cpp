#include "personal_expense/application/OperationEditor.h"
#include "personal_expense/application/StatementMerger.h"
#include "personal_expense/domain/MatchingText.h"
#include <algorithm>
#include <stdexcept>
#include <utility>
#include <set>

namespace personal_expense::application
{
void OperationEditor::resolveDuplicates(AppState& state, const std::vector<std::size_t>& indices,
    bool keep, Storage& storage)
{
    const std::set<std::size_t> selected(indices.begin(), indices.end()); // Убирает повторяющиеся номера выбранных ожидающих строк.
    if (selected.empty()) return;
    if (*selected.rbegin() >= state.pending.size()) throw std::invalid_argument("Операция не найдена");
    AppState next = state; // Готовит изменения в копии; прежнее состояние сохраняется, если запись завершится ошибкой.
    synchronizeDuplicateCounts(next);
    std::vector<PendingOperation> remaining;
    for (std::size_t i = 0; i < next.pending.size(); ++i)
    {
        const auto& p = next.pending[i];
        if (!selected.count(i)) remaining.push_back(p); // Невыбранная операция остаётся на проверке.
        else if (keep) next.transactions.push_back(p.transaction); // «Оставить»: экземпляр становится принятой операцией.
        else ++next.duplicateHistory[operationKey(p.transaction)].rejected; // «Это повтор»: помнит отклонение, не удаляя первую принятую покупку.
    }
    next.pending = std::move(remaining); // Обработанные экземпляры больше не находятся в списке ожидающих.
    storage.save(next); // Через интерфейс Storage вызывает SqliteStorage.cpp и записывает подготовленное состояние.
    state = std::move(next); // Обновляет данные в памяти только после успешного сохранения.
}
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
