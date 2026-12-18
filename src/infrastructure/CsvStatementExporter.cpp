#include "personal_expense/infrastructure/CsvStatementExporter.h"
#include "personal_expense/infrastructure/StatementImporter.h"
#include <algorithm>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
#endif

namespace personal_expense::infrastructure
{
namespace
{
std::string quoted(const std::string& value)
{
    // Формат импортёра однострочный: не подменяем переносы, иначе изменятся данные.
    if (value.find_first_of("\r\n") != std::string::npos || value.find('\0') != std::string::npos)
        throw std::invalid_argument("Экспорт невозможен: поле содержит перенос строки или нулевой символ");
    std::string result = "\"";
    for (const char character : value)
    {
        if (character == '"') result += '"'; // Удваивает кавычку внутри CSV-поля, чтобы импортёр восстановил исходное значение.
        result += character;
    }
    return result + '"';
}
std::string amountText(std::int64_t cents)
{
    const auto magnitude = cents < 0
        ? static_cast<std::uint64_t>(-(cents + 1)) + 1 : static_cast<std::uint64_t>(cents);
    const auto fraction = magnitude % 100;
    return (cents < 0 ? "-" : "") + std::to_string(magnitude / 100) + "."
        + (fraction < 10 ? "0" : "") + std::to_string(fraction);
}

// Проверка exists() перед обычным ofstream недостаточна: другой процесс может
// создать файл между проверкой и записью. CREATE_NEW/O_EXCL запрещают замену атомарно.
void writeNew(const std::filesystem::path& path, const std::string& contents)
{
    if (path.empty() || path.u8string().find('\0') != std::string::npos)
        throw std::invalid_argument("Некорректный путь экспорта");
#ifdef _WIN32
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE | DELETE, 0, nullptr,
        CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr); // Windows разрешает создать только новый файл, существующий не перезаписывается.
    if (file == INVALID_HANDLE_VALUE)
        throw std::runtime_error("Не удалось создать CSV. Выберите новое имя и существующую доступную папку");
    bool success = true;
    std::size_t position = 0;
    while (position < contents.size())
    {
        const auto size = static_cast<DWORD>((std::min)(contents.size() - position, std::size_t{1024 * 1024}));
        DWORD written = 0;
        if (!WriteFile(file, contents.data() + position, size, &written, nullptr) || written == 0)
        { success = false; break; }
        position += written;
    }
    if (success && !FlushFileBuffers(file)) success = false;
    if (!success)
    {
        // Удаляем только созданный нами файл по открытому дескриптору.
        FILE_DISPOSITION_INFO disposition{TRUE};
        SetFileInformationByHandle(file, FileDispositionInfo, &disposition, sizeof(disposition));
    }
    if (!CloseHandle(file)) success = false;
#else
    const int file = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (file < 0)
        throw std::runtime_error("Не удалось создать CSV. Выберите новое имя и существующую доступную папку");
    bool success = true;
    std::size_t position = 0;
    while (position < contents.size())
    {
        const auto written = ::write(file, contents.data() + position,
            (std::min)(contents.size() - position, std::size_t{1024 * 1024}));
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) { success = false; break; }
        position += static_cast<std::size_t>(written);
    }
    if (success && ::fsync(file) != 0) success = false;
    if (::close(file) != 0) success = false;
    if (!success) ::unlink(path.c_str());
#endif
    if (!success) throw std::runtime_error("Ошибка записи CSV: экспорт не завершён; проверьте файл назначения");
}
}

std::size_t CsvStatementExporter::exportMonth(const std::filesystem::path& path,
    const std::vector<domain::Transaction>& transactions, int year, int month) const
{
    const domain::Date valid(year, month, 1);
    // BOM помогает редакторам распознавать русский UTF-8; наш импортёр поддерживает его.
    std::string contents = "\xEF\xBB\xBF" "date;description;amount;account;category\r\n";
    std::size_t count = 0;
    for (const auto& transaction : transactions)
    {
        if (transaction.date().year() != year || transaction.date().month() != month) continue;
        if (transaction.hasCategory() && transaction.category()->name() == "Без категории")
            throw std::invalid_argument("Переименуйте настоящую категорию «Без категории» перед экспортом: это служебное обозначение отсутствия категории");
        contents += transaction.date().toIsoString() + ';' + quoted(transaction.description())
            + ';' + amountText(transaction.amountCents()) + ';' + quoted(transaction.account().name())
            + ';' + quoted(transaction.hasCategory() ? transaction.category()->name() : "Без категории") + "\r\n";
        ++count;
    }
    // Проверяем весь результат ДО создания файла, включая UTF-8 и ограничения формата.
    std::istringstream validation(contents);
    const auto checked = StatementImporter().importStream(validation); // Проверяет будущий CSV собственным импортёром до записи на диск.
    if (!checked.errors.empty() || checked.transactions.size() != count)
        throw std::invalid_argument("Данные не могут быть представлены в поддерживаемом UTF-8 CSV");
    writeNew(path, contents); // Создаёт новую копию; исходная выписка и состояние базы здесь не меняются.
    return count;
}
}
