#pragma once
#include <filesystem>

namespace personal_expense::infrastructure
{
// Только определяет путь. Папка создаётся при явном сохранении.
std::filesystem::path defaultDatabasePath();
}
