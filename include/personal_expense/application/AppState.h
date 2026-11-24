#pragma once

#include "personal_expense/application/RuleDefinition.h"
#include "personal_expense/domain/Transaction.h"
#include "personal_expense/domain/Budget.h"
#include <vector>

namespace personal_expense::application
{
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
    std::vector<domain::Transaction> transactions;
    // В новых снимках — пользовательские правила; стандартный справочник встроен в exe.
    std::vector<RuleDefinition> rules;
    std::vector<domain::Budget> budgets;
    // Точное содержимое файла позволяет узнать повторный импорт даже после переименования.
    std::vector<std::string> importedContents;
    std::vector<PendingOperation> pending;
};

}
