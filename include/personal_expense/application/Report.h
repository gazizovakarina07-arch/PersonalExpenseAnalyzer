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
    std::map<std::string, std::int64_t> named;
    std::int64_t uncategorized = 0;
    std::size_t uncategorizedCount = 0;
};
// Результат расчёта месяца. Расчёт выполняет ReportGenerator, вывод — ReportPrinter.
class Report
{
public:
    Report(int reportYear, int reportMonth)
        : year(reportYear), month(reportMonth)
    {
        const domain::Date validPeriod(year, month, 1);
    }

    int year;
    int month;
    std::size_t transactionCount = 0;
    std::int64_t income = 0;
    std::int64_t expenses = 0;
    std::int64_t difference = 0;
    CategoryTotals incomeCategories;
    CategoryTotals expenseCategories;
};
}
