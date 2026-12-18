#pragma once
#include "personal_expense/application/AppState.h"
#include "personal_expense/application/ImportResult.h"
#include "personal_expense/application/Storage.h"
#include <filesystem>
#include <optional>
#include <utility>

namespace personal_expense::application
{
struct StatementImportOutcome
{
    std::size_t added = 0;
    std::size_t pending = 0;
    std::size_t matched = 0;
    bool alreadyImported = false;
    bool saved = false;
    std::vector<ImportError> errors;
    std::optional<std::pair<int, int>> latestAddedPeriod;
};

// Читает файл один раз, объединяет и сохраняет до изменения состояния в памяти.
class StatementImportService
{
public:
    StatementImportOutcome importFile(AppState& state, const std::filesystem::path& path,
        Storage& storage) const;
};
}
