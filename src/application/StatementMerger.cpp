#include "personal_expense/application/StatementMerger.h"
#include "personal_expense/application/DefaultRules.h"
#include "personal_expense/application/TransactionCategorizer.h"
#include "personal_expense/domain/KeywordCategorizationRule.h"
#include <algorithm>
#include <set>
#include <tuple>

namespace personal_expense::application
{
MergeResult mergeStatement(const AppState& previous, const ImportResult& imported,
    const std::string& contents, const std::string& sourceName)
{
    MergeResult result{previous};
    if (std::find(previous.importedContents.begin(), previous.importedContents.end(), contents)
        != previous.importedContents.end())
    { result.alreadyImported = true; return result; }
    using Key = std::tuple<std::string, std::string, std::int64_t, std::string>;
    auto key = [](const domain::Transaction& t) {
        return Key{t.date().toIsoString(), t.description(), t.amountCents(), t.account().name()};
    };
    std::set<Key> known;
    for (const auto& t : previous.transactions) known.insert(key(t));
    for (const auto& p : previous.pending) known.insert(key(p.transaction));
    TransactionCategorizer categorizer;
    for (const auto& rule : reusableUserRules(previous.rules)) categorizer.addRule(rule.createRule());
    for (const auto& rule : defaultRules())
        categorizer.addRule(std::make_unique<domain::KeywordCategorizationRule>(rule.text, rule.category, true));
    for (auto t : imported.transactions)
    {
        if (!imported.categoriesProvided) categorizer.categorize(t);
        if (known.count(key(t)))
        { result.state.pending.push_back({std::move(t), sourceName}); ++result.pending; }
        else
        { result.state.transactions.push_back(std::move(t)); ++result.added; }
        // Не добавляем новые ключи в known: две одинаковые покупки внутри новой
        // выписки сохраняются обе, пока нет совпадений в предыдущих данных.
    }
    result.state.importedContents.push_back(contents);
    return result;
}
}
