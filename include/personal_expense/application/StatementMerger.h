#pragma once
#include "personal_expense/application/AppState.h"
#include "personal_expense/application/ImportResult.h"

namespace personal_expense::application
{
struct MergeResult
{
    AppState state;
    std::size_t added = 0;
    std::size_t pending = 0;
    std::size_t matched = 0;
    bool alreadyImported = false;
};
// Готовит новый снимок. Исходные данные не меняются даже при ошибке.
MergeResult mergeStatement(const AppState& previous, const ImportResult& imported,
    const std::string& contents, const std::string& sourceName);
// Восстановление счётчиков старой базы в памяти; файл не изменяется.
void upgradeDuplicateHistory(AppState& state);
void synchronizeDuplicateCounts(AppState& state);
}
