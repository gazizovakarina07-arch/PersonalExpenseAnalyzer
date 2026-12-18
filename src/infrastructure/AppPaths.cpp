#include "personal_expense/infrastructure/AppPaths.h"
#include <cstdlib>
#include <stdexcept>

namespace personal_expense::infrastructure
{
std::filesystem::path defaultDatabasePath()
{
#ifdef _WIN32
    // Широкая строка сохраняет русские буквы в имени пользователя Windows.
    const wchar_t* root = _wgetenv(L"LOCALAPPDATA"); // Берёт системную папку данных пользователя Windows, а не папку запуска программы.
    if (!root || !*root) throw std::runtime_error("Не найдена папка данных пользователя Windows");
    const std::filesystem::path folder(root);
#else
    // Подготовка к переносу; проверка macOS потребует отдельной сборки.
    const char* root = std::getenv("HOME");
    if (!root || !*root) throw std::runtime_error("Не найдена домашняя папка пользователя");
    const auto folder = std::filesystem::u8path(root) / "Library" / "Application Support";
#endif
    if (!folder.is_absolute()) throw std::runtime_error("Папка данных пользователя должна иметь абсолютный путь");
    return folder / "PersonalExpenseAnalyzer" / "personal_expenses.db"; // Только вычисляет путь; открывает файл базы SqliteStorage.cpp.
}
}
