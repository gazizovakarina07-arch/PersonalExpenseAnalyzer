#pragma once
#include "personal_expense/domain/Date.h"
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>

namespace personal_expense::application
{
// Она хранит итоги одного набора категорий. В отчёте будет два таких набора: доходы и расходы.
struct CategoryTotals
{
    std::map<std::string, std::int64_t> named; // Таблица «название категории → накопленная сумма в копейках».
    std::int64_t uncategorized = 0; // Сумма операций без категории, отдельно от именованных категорий.
    std::size_t uncategorizedCount = 0;
};
// Результат расчёта месяца. ReportGenerator считает, страницы GUI отображают итоги.
class Report
{
public:
    Report(int reportYear, int reportMonth)
        : year(reportYear), month(reportMonth)
    {
        const domain::Date validPeriod(year, month, 1); // Date.cpp проверяет допустимость года и месяца при создании отчёта.
    }

    int year;
    int month;
    std::size_t transactionCount = 0; // Количество учтённых операций месяца; заполняется ReportGenerator.cpp.
    std::int64_t income = 0; // Общий доход в целых копейках.
    std::int64_t expenses = 0; // Общие расходы положительным числом копеек.
    std::int64_t difference = 0; // Доходы минус расходы месяца; это не банковский остаток.
    CategoryTotals incomeCategories;
    CategoryTotals expenseCategories;
};
}
