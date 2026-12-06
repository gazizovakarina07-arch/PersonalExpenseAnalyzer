#include "personal_expense/application/ReportGenerator.h"
#include "personal_expense/presentation/ConsoleMenu.h"
#include "personal_expense/presentation/ReportPrinter.h"
#include "personal_expense/application/DefaultRules.h"
#include "personal_expense/application/UnusualExpenseDetector.h"
#include "personal_expense/domain/KeywordCategorizationRule.h"
#include <charconv>
#include <memory>
#include <stdexcept>
#include <utility>

namespace personal_expense::presentation
{
namespace
{
// getline читает всю строку, включая пробелы в русских названиях.
// false означает EOF: пользователь закрыл ввод, нельзя бесконечно повторять меню.
bool prompt(std::istream& input, std::ostream& output, const char* message, std::string& value)
{
    output << message << std::flush;
    if (!std::getline(input, value)) return false;
    if (!value.empty() && value.back() == '\r') value.pop_back();
    if (value == ":отмена") throw std::invalid_argument("Действие отменено");
    return true;
}
std::size_t number(const std::string& text)
{
    std::size_t value = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size())
        throw std::invalid_argument("Введите целый номер без дополнительных символов");
    return value;
}
}

ConsoleMenu::ConsoleMenu(std::vector<domain::Transaction>& transactions, int year, int month,
    SaveFunction save, ExportFunction exporter)
    : transactions_(transactions), year_(year), month_(month), save_(std::move(save)), exporter_(std::move(exporter))
{
    const domain::Date valid(year, month, 1);
    initializeDefaults();
}

ConsoleMenu::ConsoleMenu(application::AppState& loadedState, int year, int month,
    std::filesystem::path database, SaveFunction save, ExportFunction exporter)
    : transactions_(loadedState.transactions), year_(year), month_(month),
      save_(std::move(save)), exporter_(std::move(exporter)), database_(std::filesystem::absolute(database))
{
    const domain::Date valid(year, month, 1);
    initializeDefaults();
    // Стандартные правила доступны как резерв, но не меняют загруженные операции.
    for (const auto& rule : application::reusableUserRules(loadedState.rules))
    {
        rule.createRule(); // Не маскируем неизвестный kind значением Keyword.
        addRule(rule.kind == application::RuleKind::ExactDescription, rule.text, rule.category);
    }
    budgetMenu_.restore(loadedState.budgets);
    importedContents_ = loadedState.importedContents;
    pending_ = loadedState.pending;
    dirty_ = false;
}

void ConsoleMenu::addRule(bool exact, const std::string& text, domain::Category category)
{
    application::RuleDefinition definition{
        exact ? application::RuleKind::ExactDescription : application::RuleKind::Keyword,
        text, std::move(category)};
    auto rule = definition.createRule();
    // Сначала проверены все настройки. Если добавление правила не удалось,
    // откатываем описание, чтобы список отображал реальный порядок.
    descriptions_.push_back(std::move(definition));
    try { categorizer_.addRule(std::move(rule)); }
    catch (...) { descriptions_.pop_back(); throw; }
    dirty_ = true;
}

void ConsoleMenu::applyInitialRules()
{
    for (auto& transaction : transactions_)
        if (categorize(transaction)) dirty_ = true;
}

void ConsoleMenu::initializeDefaults()
{
    defaults_ = application::defaultRules();
    for (const auto& rule : defaults_)
        defaultCategorizer_.addRule(std::make_unique<domain::KeywordCategorizationRule>(
            rule.text, rule.category, true));
}

bool ConsoleMenu::categorize(domain::Transaction& transaction)
{
    // Первый набор всегда пользовательский. Оба обработчика сохраняют имеющуюся категорию.
    return categorizer_.categorize(transaction) || defaultCategorizer_.categorize(transaction);
}

void ConsoleMenu::importUserRules(const std::vector<application::RuleDefinition>& rules)
{
    for (const auto& rule : application::reusableUserRules(rules))
    {
        rule.createRule();
        addRule(rule.kind == application::RuleKind::ExactDescription, rule.text, rule.category);
    }
}

void ConsoleMenu::useAutomaticStorage(std::filesystem::path database, bool newImport)
{
    database_ = std::filesystem::absolute(database);
    automaticStorage_ = true;
    confirmReplacement_ = newImport;
}

application::AppState ConsoleMenu::snapshot() const
{
    return {transactions_, descriptions_, budgetMenu_.budgets(), importedContents_, pending_};
}

void ConsoleMenu::importBudgets(const std::vector<domain::Budget>& budgets)
{
    budgetMenu_.restore(budgets);
    if (!budgets.empty()) dirty_ = true;
}

std::vector<std::size_t> ConsoleMenu::selectedIndices() const
{
    std::vector<std::size_t> indices;
    for (std::size_t i = 0; i < transactions_.size(); ++i)
        if (transactions_[i].date().year() == year_ && transactions_[i].date().month() == month_)
            indices.push_back(i);
    return indices;
}

void ConsoleMenu::showTransactions(std::ostream& output) const
{
    const auto indices = selectedIndices();
    if (indices.empty()) output << "В выбранном месяце нет операций.\n";
    for (std::size_t i = 0; i < indices.size(); ++i)
    {
        const auto& transaction = transactions_[indices[i]];
        output << i + 1 << " | " << transaction.date().toIsoString()
            << " | " << transaction.description() << " | "
            << formatMoney(transaction.amountCents()) << " ₽ | "
            << transaction.account().name() << " | "
            << (transaction.hasCategory() ? transaction.category()->name() : "Без категории") << '\n';
    }
}

bool ConsoleMenu::assignCategory(std::istream& input, std::ostream& output)
{
    showTransactions(output);
    const auto indices = selectedIndices();
    if (indices.empty()) return true;
    std::string value;
    if (!prompt(input, output, "Номер операции: ", value)) return false;
    const auto selected = number(value);
    if (selected == 0 || selected > indices.size())
        throw std::invalid_argument("Нет операции с таким номером в выбранном месяце");
    auto& transaction = transactions_[indices[selected - 1]];
    if (!prompt(input, output, "Название категории: ", value)) return false;
    if (value == "Без категории")
        throw std::invalid_argument("Название «Без категории» зарезервировано для отсутствующей категории");
    const bool changed = !transaction.hasCategory() || transaction.category()->name() != value;
    transaction.assignCategory(domain::Category(value, transaction.isIncome()
        ? domain::CategoryType::Income : domain::CategoryType::Expense));
    if (changed) dirty_ = true;
    output << "Категория назначена только этой операции. Правило не создавалось.\n";
    return true;
}

bool ConsoleMenu::createRule(std::istream& input, std::ostream& output)
{
    std::string kind, text, name, type;
    if (!prompt(input, output, "Вид: 1 — содержит текст, 2 — точное описание: ", kind)) return false;
    if (kind != "1" && kind != "2") throw std::invalid_argument("Выберите вид правила 1 или 2");
    if (!prompt(input, output, "Текст для поиска (регистр и е/ё не различаются): ", text)) return false;
    if (!prompt(input, output, "Название категории: ", name)) return false;
    if (name == "Без категории")
        throw std::invalid_argument("Название «Без категории» зарезервировано для отсутствующей категории");
    if (!prompt(input, output, "Тип: 1 — расход, 2 — доход: ", type)) return false;
    if (type != "1" && type != "2") throw std::invalid_argument("Выберите тип 1 или 2");
    addRule(kind == "2", text, domain::Category(name, type == "1"
        ? domain::CategoryType::Expense : domain::CategoryType::Income));
    output << "Правило добавлено. Чтобы обработать покупки без категории, выберите пункт 5.\n";
    return true;
}

void ConsoleMenu::showRules(std::ostream& output) const
{
    output << "Ваши правила:\n";
    for (std::size_t i = 0; i < descriptions_.size(); ++i)
    {
        const auto& rule = descriptions_[i];
        output << i + 1 << " | "
            << (rule.kind == application::RuleKind::ExactDescription ? "Точно" : "Содержит")
            << " «" << rule.text << "» → " << rule.category.name()
            << " | " << (rule.category.type() == domain::CategoryType::Income ? "доход" : "расход") << '\n';
    }
    output << "Стандартные правила:\n";
    for (std::size_t i = 0; i < defaults_.size(); ++i)
        output << "С" << i + 1 << " | «" << defaults_[i].text << "» → " << defaults_[i].category.name()
            << " | " << (defaults_[i].category.type() == domain::CategoryType::Income ? "доход" : "расход") << '\n';
}

void ConsoleMenu::applyRules(std::ostream& output)
{
    std::size_t assigned = 0, unknown = 0;
    for (auto index : selectedIndices())
    {
        if (categorize(transactions_[index])) { ++assigned; dirty_ = true; }
        if (!transactions_[index].hasCategory()) ++unknown;
    }
    output << "В выбранном месяце категории назначены: " << assigned
        << "\nОстались без категории: " << unknown << '\n';
}

bool ConsoleMenu::save(std::istream& input, std::ostream& output)
{
    if (!save_) throw std::runtime_error("Хранилище не подключено");
    auto target = database_;
    if (automaticStorage_ && confirmReplacement_ && std::filesystem::exists(target))
    {
        std::string answer;
        if (!prompt(input, output,
            "Новая выписка заменит весь сохранённый снимок (операции, правила и бюджеты), включая другие месяцы. 1 — заменить, 2 — отмена: ", answer))
            return false;
        if (answer == "2") { output << "Сохранение отменено.\n"; return false; }
        if (answer != "1") throw std::invalid_argument("Выберите 1 или 2");
    }
    if (target.empty())
    {
        std::string value;
        if (!prompt(input, output, "Путь к базе (например data/personal_expenses.db), без кавычек: ", value))
            return false;
        if (value.find_first_not_of(" \t\r\n") == std::string::npos)
            throw std::invalid_argument("Путь не должен быть пустым");
        target = std::filesystem::absolute(std::filesystem::u8path(value));
        if (std::filesystem::exists(target))
        {
            if (!prompt(input, output,
                "Файл существует. Заменить весь сохранённый снимок? 1 — да, 2 — отмена: ", value))
                return false;
            if (value == "2") { output << "Сохранение отменено.\n"; return false; }
            if (value != "1") throw std::invalid_argument("Выберите 1 или 2");
        }
    }
    // При исключении путь и dirty не меняются: можно повторить запись через меню.
    save_(target, snapshot());
    database_ = std::move(target);
    dirty_ = false;
    confirmReplacement_ = false;
    if (automaticStorage_) output << "Сохранено.\n";
    else output << "Состояние сохранено: " << database_.u8string() << '\n';
    return true;
}

bool ConsoleMenu::exportCsv(std::istream& input, std::ostream& output)
{
    if (!exporter_) throw std::runtime_error("Экспорт не подключён");
    const auto period = domain::Date(year_, month_, 1).toIsoString().substr(0, 7);
    const auto basename = "expenses_" + period;
    std::filesystem::path suggested = basename + ".csv";
    for (std::size_t suffix = 2; std::filesystem::exists(suggested); ++suffix)
        suggested = basename + "_" + std::to_string(suffix) + ".csv";
    output << "Экспорт за " << period << ". Имя файла: " << suggested.u8string() << '\n';
    std::string value;
    if (!prompt(input, output, "Новый файл (Enter — предложенное имя), без кавычек: ", value)) return false;
    const auto target = std::filesystem::absolute(value.empty() ? suggested : std::filesystem::u8path(value));
    if (std::filesystem::exists(target))
        throw std::invalid_argument("Файл уже существует. Выберите другое имя; перезапись запрещена");
    const auto count = exporter_(target, transactions_, year_, month_);
    output << "Экспортировано операций: " << count << "\nФайл: " << target.u8string() << '\n';
    // Экспорт не меняет операции, правила и признак несохранённых изменений.
    return true;
}

bool ConsoleMenu::run(std::istream& input, std::ostream& output)
{
    output << (automaticStorage_ ? "\nИзменения сохраняются автоматически.\n" : "\nДля сохранения выберите 7.\n");
    bool running = true;
    bool discarded = false;
    while (running)
    {
        output << "\n1 — Операции\n2 — Изменить категорию\n"
            << "3 — Создать правило\n4 — Правила\n5 — Определить неизвестные категории\n6 — Отчёт\n";
        if (!automaticStorage_ || dirty_) output << "7 — Сохранить\n";
        output << "8 — Экспортировать\n9 — Бюджеты\n10 — Необычные расходы\n";
        if (!pending_.empty()) output << "11 — Проверить совпадения (" << pending_.size() << ")\n";
        if (!importErrors_.empty()) output << "12 — Ошибки выписки (" << importErrors_.size() << ")\n";
        output << "0 — Выход\n";
        if (dirty_) output << "Есть несохранённые изменения.\n";
        std::string choice;
        try
        {
            if (!prompt(input, output, "Выбор: ", choice)) break;
            if (choice == "0")
            {
                if (!dirty_) break;
                std::string exitChoice;
                if (!prompt(input, output,
                    "1 — Сохранить и выйти, 2 — Выйти без сохранения, 3 — Вернуться в меню: ", exitChoice)) break;
                if (exitChoice == "1") { if (save(input, output)) break; }
                else if (exitChoice == "2") { discarded = true; break; }
                else if (exitChoice != "3") throw std::invalid_argument("Выберите 1, 2 или 3");
                continue;
            }
            if (choice == "1") showTransactions(output);
            else if (choice == "2") running = assignCategory(input, output);
            else if (choice == "3") running = createRule(input, output);
            else if (choice == "4") showRules(output);
            else if (choice == "5") applyRules(output);
            else if (choice == "6") printReport(output,
                application::ReportGenerator().generate(transactions_, year_, month_), automaticStorage_);
            else if (choice == "7") save(input, output);
            else if (choice == "8") running = exportCsv(input, output);
            else if (choice == "9")
            {
                running = budgetMenu_.run(input, output, transactions_, year_, month_, automaticStorage_);
                if (budgetMenu_.takeChanged()) dirty_ = true;
            }
            else if (choice == "10")
            {
                const auto report = application::UnusualExpenseDetector().analyze(transactions_, year_, month_);
                output << "Необычные расходы за " << domain::Date(year_, month_, 1).toIsoString().substr(0, 7)
                    << ":\n";
                for (const auto& finding : report.expenses)
                {
                    const auto& t = transactions_[finding.transactionIndex];
                    output << t.date().toIsoString() << " | " << t.description() << " | "
                        << formatMoney(t.amountCents()).substr(1) << " ₽ | " << t.account().name()
                        << " | " << (t.hasCategory() ? t.category()->name() : "Без категории") << '\n';
                    if (finding.aboveThreshold) output << "Причина: сумма превышает порог 20 000,00 ₽.\n";
                    if (finding.aboveCategoryMedian)
                        output << "Причина: сумма больше тройной медианы остальных расходов категории — "
                            << formatMoney(static_cast<std::int64_t>(finding.medianCents))
                            << (finding.medianHalfCent ? "5" : "") << " ₽; разница не менее 1 000,00 ₽.\n";
                }
                if (report.expenses.empty()) output << "Необычных расходов по выбранным критериям не найдено.\n";
                if (report.insufficientHistory) output << "Сравнение с медианой недоступно для операций: "
                    << report.insufficientHistory << " — недостаточно других расходов категории.\n";
                if (report.withoutCategory) output << "Операций без категории: " << report.withoutCategory
                    << ". Для них проверен только порог 20 000,00 ₽.\n";
            }
            else if (choice == "11") running = reviewPending(input, output);
            else if (choice == "12")
            {
                if (importErrors_.empty()) output << "Ошибок нет.\n";
                for (const auto& error : importErrors_) output << "Строка " << error.line << ": " << error.message << '\n';
            }
            else output << "Выберите пункт меню.\n";
            if (automaticStorage_ && dirty_) save(input, output);
        }
        catch (const std::invalid_argument& error)
        { output << "Сообщение: " << error.what() << ". Повторите действие через меню.\n"; }
        catch (const std::overflow_error& error)
        { output << "Ошибка отчёта: " << error.what() << '\n'; }
        catch (const std::runtime_error& error)
        { output << "Ошибка: " << error.what() << ". Данные сеанса остаются в памяти.\n"; }
        if (!input) break;
    }
    if (dirty_) output << "Сеанс завершён без сохранения изменений. Ранее сохранённые данные не изменены.\n";
    else output << "До свидания.\n";
    return !dirty_ || discarded;
}

bool ConsoleMenu::reviewPending(std::istream& input, std::ostream& output)
{
    if (pending_.empty()) { output << "Совпадений для проверки нет.\n"; return true; }
    for (std::size_t i = 0; i < pending_.size(); ++i)
    {
        const auto& item = pending_[i]; const auto& t = item.transaction;
        output << i + 1 << " | " << t.date().toIsoString() << " | " << t.description()
            << " | " << formatMoney(t.amountCents()) << " ₽ | " << t.account().name()
            << " | " << item.sourceName << '\n';
    }
    output << "Эти операции пока не учтены в отчётах.\n";
    std::string value;
    if (!prompt(input, output, "Номер операции (0 — вернуться позже): ", value)) return false;
    const auto selected = number(value);
    if (selected == 0) return true;
    if (selected > pending_.size()) throw std::invalid_argument("Нет операции с таким номером");
    const auto& candidate = pending_[selected - 1].transaction;
    for (const auto& old : transactions_)
        if (old.date().toIsoString() == candidate.date().toIsoString() && old.description() == candidate.description()
            && old.amountCents() == candidate.amountCents() && old.account().name() == candidate.account().name())
            output << "Уже учтено: " << old.date().toIsoString() << " | " << old.description() << " | "
                << formatMoney(old.amountCents()) << " ₽ | " << (old.hasCategory() ? old.category()->name() : "Без категории") << '\n';
    if (!prompt(input, output, "1 — Это другая покупка, добавить; 2 — Это повтор, пропустить; 0 — позже: ", value)) return false;
    if (value == "0") return true;
    if (value != "1" && value != "2") throw std::invalid_argument("Выберите 0, 1 или 2");
    if (value == "1") transactions_.push_back(candidate);
    pending_.erase(pending_.begin() + static_cast<std::ptrdiff_t>(selected - 1));
    dirty_ = true;
    output << (value == "1" ? "Операция добавлена.\n" : "Повтор пропущен.\n");
    return true;
}
}
