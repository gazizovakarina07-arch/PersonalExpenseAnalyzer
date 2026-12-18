#pragma once
#include "personal_expense/application/AppState.h"
#include "personal_expense/application/Storage.h"

namespace personal_expense::application
{
// Сначала запись снимка; при сбое сохранения в памяти остаётся прежнее состояние.
class OperationEditor
{
public:
    static void changeCategory(AppState& state, std::size_t index,
        std::optional<domain::Category> category, Storage& storage);
    static void createExactRule(AppState& state, std::size_t index,
        domain::Category category, Storage& storage);
    static void changeRuleCategory(AppState& state, std::size_t index,
        domain::Category category, Storage& storage);
    static void removeRule(AppState& state, std::size_t index, Storage& storage);
    static void resolveDuplicates(AppState& state, const std::vector<std::size_t>& indices,
        bool keep, Storage& storage);
};
}
