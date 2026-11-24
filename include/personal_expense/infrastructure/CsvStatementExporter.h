#pragma once
#include "personal_expense/domain/Transaction.h"
#include <filesystem>
#include <vector>

namespace personal_expense::infrastructure
{
class CsvStatementExporter
{
public:
    // Экспорт только указанного месяца. Создаёт исключительно НОВЫЙ файл.
    // Возвращает число операций; пустой месяц даёт файл только с заголовком.
    std::size_t exportMonth(const std::filesystem::path& path,
        const std::vector<domain::Transaction>& transactions, int year, int month) const;
};
}
