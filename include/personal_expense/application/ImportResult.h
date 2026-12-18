#pragma once

#include "personal_expense/domain/Transaction.h"

#include <cstddef>
#include <string>
#include <vector>

namespace personal_expense::application
{

// Ошибка одной строки CSV.
struct ImportError
{
    std::size_t line; // Номер физической строки CSV, начиная с 1 для заголовка.
    std::string message; // Причина отклонения строки; показывается в ImportErrorsDialog.cpp.
};

// Результат чтения файла: операции и ошибки.
struct ImportResult
{
    std::vector<domain::Transaction> transactions; // Успешно созданные операции; далее передаются в StatementMerger.cpp.
    std::vector<ImportError> errors; // Ошибки отдельных строк не мешают обработать остальные строки.

    // true — категории уже записаны в пятистолбцовом файле.
    bool categoriesProvided = false;
};

}
