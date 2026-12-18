#include "personal_expense/application/StatementMerger.h"
#include "personal_expense/application/DefaultRules.h"
#include "personal_expense/application/TransactionCategorizer.h"
#include "personal_expense/domain/KeywordCategorizationRule.h"
#include "personal_expense/infrastructure/StatementImporter.h"
#include <algorithm>
#include <sstream>
#include <stdexcept>
#include <limits>

namespace personal_expense::application
{
namespace
{
using Counts = std::map<OperationKey, std::int64_t>; // Таблица «ключ операции → число одинаковых экземпляров».
}
void synchronizeDuplicateCounts(AppState& state)
{
    Counts counts;
    for (const auto& t : state.transactions) ++counts[operationKey(t)]; // Считает принятые экземпляры каждого ключа.
    for (const auto& p : state.pending) ++counts[operationKey(p.transaction)]; // Добавляет уже ожидающие решения экземпляры.
    for (const auto& entry : counts)
    {
        auto& history = state.duplicateHistory[entry.first];
        if (history.rejected < 0 || history.observed < history.rejected)
            throw std::invalid_argument("Некорректная история повторов");
        if (history.rejected > std::numeric_limits<std::int64_t>::max() - entry.second)
            throw std::overflow_error("Переполнение количества операций");
        history.observed = std::max(history.observed, entry.second + history.rejected); // История должна помнить и текущие, и ранее отклонённые экземпляры.
    }
}

void upgradeDuplicateHistory(AppState& state)
{
    Counts accepted, fromFiles; // Восстановление старой базы: принятые экземпляры и максимум по сохранённым CSV.
    for (const auto& t : state.transactions) ++accepted[operationKey(t)];
    // Максимум по файлам, а не сумма: периоды выписок пересекаются.
    for (const auto& contents : state.importedContents)
    {
        try
        {
            std::istringstream input(contents);
            const auto imported = infrastructure::StatementImporter().importStream(input); // StatementImporter.cpp разбирает текст ранее импортированного файла.
            Counts counts;
            for (const auto& t : imported.transactions) ++counts[operationKey(t)];
            for (const auto& entry : counts)
                fromFiles[entry.first] = std::max(fromFiles[entry.first], entry.second); // Берёт максимум по выпискам, чтобы их пересечение не увеличивало число покупок.
        }
        catch (const std::runtime_error&)
        {
            // Без достоверной истории ожидающие записи сохраняются для ручной проверки.
            synchronizeDuplicateCounts(state);
            return;
        }
    }
    Counts retained;
    std::vector<PendingOperation> pending;
    for (const auto& p : state.pending)
    {
        const auto key = operationKey(p.transaction);
        const auto found = fromFiles.find(key);
        if (found != fromFiles.end() && found->second >= accepted[key]
            && retained[key] >= found->second - accepted[key]) continue; // Убирает лишние ожидающие копии сверх количества, восстановленного из файлов.
        ++retained[key];
        pending.push_back(p);
    }
    state.pending = std::move(pending);
    for (const auto& entry : fromFiles)
        state.duplicateHistory[entry.first].observed = entry.second;
    synchronizeDuplicateCounts(state);
}

MergeResult mergeStatement(const AppState& previous, const ImportResult& imported,
    const std::string& contents, const std::string& sourceName)
{
    MergeResult result{previous}; // Готовит новое состояние в копии, не изменяя прежнее состояние вызывающей стороны.
    if (std::find(previous.importedContents.begin(), previous.importedContents.end(), contents)
        != previous.importedContents.end())
    { result.alreadyImported = true; return result; } // Точно такое содержимое уже импортировали; имя файла не важно.
    synchronizeDuplicateCounts(result.state);
    TransactionCategorizer categorizer;
    for (const auto& rule : reusableUserRules(previous.rules)) categorizer.addRule(rule.createRule()); // Пользовательские правила проверяются раньше стандартных.
    for (const auto& rule : defaultRules())
        categorizer.addRule(std::make_unique<domain::KeywordCategorizationRule>(rule.text, rule.category, true)); // Создаёт стандартное правило поиска с границами слова.
    Counts inFile; // Счётчики только текущего файла; следующий импорт начнёт их с нуля.
    for (auto t : imported.transactions)
    {
        const auto key = operationKey(t); // AppState.h собирает дату, описание, сумму и счёт; категория не входит в ключ.
        const auto occurrence = ++inFile[key]; // Номер одинакового экземпляра в текущем файле: 1, 2, 3...
        auto& history = result.state.duplicateHistory[key]; // Получает историю по ссылке; для нового ключа счётчики равны нулю.
        if (occurrence <= history.observed) { ++result.matched; continue; } // Известный экземпляр не добавляется и повторно не отправляется на проверку.
        if (!imported.categoriesProvided) categorizer.categorize(t); // TransactionCategorizer.cpp назначает категорию, если в CSV нет её столбца.
        if (occurrence == 1)
        { result.state.transactions.push_back(std::move(t)); ++result.added; } // Первый новый экземпляр сразу принимается в финансовые итоги.
        else
        { result.state.pending.push_back({std::move(t), sourceName}); ++result.pending; } // Дополнительный новый экземпляр может быть отдельной покупкой: решение за пользователем.
        history.observed = occurrence; // Запоминает достигнутое число экземпляров для следующих пересекающихся выписок.
    }
    result.state.importedContents.push_back(contents); // Сохраняет содержимое для распознавания повторного импорта всего файла.
    return result;
}
}
