#include "personal_expense/application/StatementImportService.h"
#include "personal_expense/application/StatementMerger.h"
#include "personal_expense/infrastructure/CsvStatementImporter.h"
#include <algorithm>
#include <fstream>
#include <iterator>
#include <sstream>
#include <stdexcept>

namespace personal_expense::application
{
StatementImportOutcome StatementImportService::importFile(AppState& state,
    const std::filesystem::path& path, Storage& storage) const
{
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("Не удалось открыть выписку");
    const std::string contents((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (file.bad()) throw std::runtime_error("Не удалось прочитать выписку");
    std::istringstream input(contents);
    auto imported = infrastructure::CsvStatementImporter().importStream(input);
    auto merged = mergeStatement(state, imported, contents, path.filename().u8string());

    StatementImportOutcome result;
    result.errors = std::move(imported.errors);
    result.alreadyImported = merged.alreadyImported;
    if (result.alreadyImported) return result;
    // Пустой файл с заголовком или полностью ошибочный файл не создаёт сохранение.
    if (imported.transactions.empty()) return result;

    result.added = merged.added;
    result.pending = merged.pending;
    for (std::size_t i = state.transactions.size(); i < merged.state.transactions.size(); ++i)
    {
        const auto& date = merged.state.transactions[i].date();
        const auto period = std::make_pair(date.year(), date.month());
        if (!result.latestAddedPeriod || period > *result.latestAddedPeriod)
            result.latestAddedPeriod = period;
    }
    storage.save(merged.state); // Любая ошибка оставляет прежний AppState.
    state = std::move(merged.state);
    result.saved = true;
    return result;
}
}
