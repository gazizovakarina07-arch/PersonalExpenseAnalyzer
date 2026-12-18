#pragma once

#include "personal_expense/application/RuleDefinition.h"
#include "personal_expense/domain/Transaction.h"
#include "personal_expense/domain/Budget.h"
#include <vector>
#include <map>
#include <tuple>

namespace personal_expense::application
{
// Категория не входит в идентичность покупки: ручные назначения сохраняются.
using OperationKey = std::tuple<int, int, int, std::string, std::int64_t, std::string>; // Год, месяц, день, описание, копейки, счёт — ключ точного сравнения операций.
inline OperationKey operationKey(const domain::Transaction& t)
{
    return {t.date().year(), t.date().month(), t.date().day(), t.description(),
        t.amountCents(), t.account().name()};
}
struct DuplicateHistory
{
    std::int64_t observed = 0; // Число уже известных экземпляров ключа, включая ожидающие и отклонённые.
    std::int64_t rejected = 0; // Сколько экземпляров пользователь признал повторами; решение сохраняется.
    bool operator==(const DuplicateHistory& other) const
    { return observed == other.observed && rejected == other.rejected; }
};
struct PendingOperation
{
    domain::Transaction transaction;
    std::string sourceName;
};
// Снимок данных всего сеанса, а не только выбранного месяца.
// Пока самостоятельных каталогов счетов и категорий нет:
// их значения входят в транзакции, настройки правил и бюджеты.
struct AppState
{
    std::vector<domain::Transaction> transactions; // Принятые операции всех месяцев; используются отчётами и бюджетами.
    // В новых снимках — пользовательские правила; стандартный справочник встроен в exe.
    std::vector<RuleDefinition> rules;
    std::vector<domain::Budget> budgets;
    // Точное содержимое файла позволяет узнать повторный импорт даже после переименования.
    std::vector<std::string> importedContents;
    std::vector<PendingOperation> pending; // Ожидают решения о повторе; в финансовых итогах пока не участвуют.
    std::map<OperationKey, DuplicateHistory> duplicateHistory; // По ключу операции находит её историю совпадений.
};

}
