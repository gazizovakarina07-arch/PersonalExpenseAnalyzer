#pragma once

#include "personal_expense/application/ImportResult.h"

#include <filesystem>
#include <istream>

namespace personal_expense::infrastructure
{

// Читает поддерживаемый приложением формат CSV.
class StatementImporter
{
public:
    // Открывает файл и передаёт поток разборщику.
    application::ImportResult importFile(
        const std::filesystem::path& path) const;

    // Разбирает уже открытый поток.
    application::ImportResult importStream(
        std::istream& input) const;
};

}
