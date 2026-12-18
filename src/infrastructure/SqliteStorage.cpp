#include "personal_expense/infrastructure/SqliteStorage.h"
#include "personal_expense/application/StatementMerger.h"
#ifdef _WIN32
#include <winsqlite/winsqlite3.h>
#else
#include <sqlite3.h>
#endif
#include <limits>
#include <map>
#include <stdexcept>
#include <utility>

namespace personal_expense::infrastructure
{
namespace
{
constexpr int applicationId = 1346715905;
constexpr int schemaVersion = 4; // Номер структуры таблиц; checkSchema() сравнивает его с PRAGMA user_version.

[[noreturn]] void fail(sqlite3* db, const char* action)
{
    throw std::runtime_error(std::string(action) + ": " + sqlite3_errmsg(db));
}

// RAII: деструкторы закрывают ресурсы даже при исключении.
class Connection
{
public:
    sqlite3* db = nullptr;
    Connection(const std::filesystem::path& path, int flags)
    {
        const auto filename = path.u8string();
        if (filename.find('\0') != std::string::npos)
            throw std::invalid_argument("Путь к базе содержит нулевой символ");
        if (sqlite3_open_v2(filename.c_str(), &db, flags, nullptr) != SQLITE_OK)
        {
            const std::string message = db ? sqlite3_errmsg(db) : "нет памяти";
            sqlite3_close(db);
            throw std::runtime_error("Не удалось открыть базу SQLite: " + message);
        }
        sqlite3_busy_timeout(db, 1000); // При занятой базе движок ждёт освобождения до 1000 миллисекунд.
    }
    ~Connection() { sqlite3_close(db); }
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;
    void exec(const char* sql)
    {
        if (sqlite3_exec(db, sql, nullptr, nullptr, nullptr) != SQLITE_OK) // Передаёт SQL движку SQLite для выполнения; ошибка станет исключением C++.
            fail(db, "Ошибка команды SQLite");
    }
};

class Statement
{
    sqlite3* db_;
    sqlite3_stmt* statement_ = nullptr;
public:
    Statement(Connection& connection, const char* sql) : db_(connection.db)
    {
        if (sqlite3_prepare_v2(db_, sql, -1, &statement_, nullptr) != SQLITE_OK) // Подготавливает SQL; значения параметров ? будут переданы отдельно.
            fail(db_, "Не удалось подготовить SQL");
    }
    ~Statement() { sqlite3_finalize(statement_); }
    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;
    void integer(int position, std::int64_t value)
    {
        if (sqlite3_bind_int64(statement_, position, value) != SQLITE_OK) // Передаёт число в параметр ?; номера параметров начинаются с 1.
            fail(db_, "Ошибка привязки числа");
    }
    void text(int position, const std::string& value)
    {
        if (value.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
            throw std::invalid_argument("Текст слишком длинный для SQLite");
        // Значения передаются отдельно от SQL: кавычки в названиях безопасны.
        if (sqlite3_bind_text(statement_, position, value.data(),
            static_cast<int>(value.size()), SQLITE_TRANSIENT) != SQLITE_OK)
            fail(db_, "Ошибка привязки текста");
    }
    void null(int position)
    {
        if (sqlite3_bind_null(statement_, position) != SQLITE_OK) fail(db_, "Ошибка NULL");
    }
    bool next()
    {
        const int result = sqlite3_step(statement_); // Выполняет INSERT либо получает очередную строку SELECT.
        if (result == SQLITE_ROW) return true; // Есть строка результата; её поля можно получить через integer()/text().
        if (result == SQLITE_DONE) return false; // Выполнение закончено, следующей строки результата нет.
        fail(db_, "Ошибка выполнения SQL");
    }
    void execute()
    {
        if (next()) throw std::runtime_error("Неожиданный результат записи SQLite");
        if (sqlite3_reset(statement_) != SQLITE_OK) fail(db_, "Ошибка сброса SQL");
        sqlite3_clear_bindings(statement_); // Убирает параметры перед повторным использованием подготовленного INSERT.
    }
    bool isNull(int column) const { return sqlite3_column_type(statement_, column) == SQLITE_NULL; }
    std::int64_t integer(int column) const
    {
        if (sqlite3_column_type(statement_, column) != SQLITE_INTEGER)
            throw std::runtime_error("Повреждена база: ожидалось целое число");
        return sqlite3_column_int64(statement_, column);
    }
    std::string text(int column) const
    {
        if (sqlite3_column_type(statement_, column) != SQLITE_TEXT)
            throw std::runtime_error("Повреждена база: ожидался текст");
        const auto value = sqlite3_column_text(statement_, column);
        if (!value) fail(db_, "Ошибка чтения текста");
        return std::string(reinterpret_cast<const char*>(value), sqlite3_column_bytes(statement_, column));
    }
};

class AtomicTransaction
{
    Connection& connection_;
    bool committed_ = false;
public:
    AtomicTransaction(Connection& connection, bool writing) : connection_(connection)
    { connection_.exec(writing ? "BEGIN IMMEDIATE" : "BEGIN"); } // Начинает группу SQL-команд с общим завершением COMMIT или ROLLBACK.
    ~AtomicTransaction()
    {
        if (!committed_) sqlite3_exec(connection_.db, "ROLLBACK", nullptr, nullptr, nullptr); // При выходе без успешного commit() отменяет изменения транзакции.
    }
    void commit() { connection_.exec("COMMIT"); committed_ = true; }
};

std::int64_t scalar(Connection& connection, const char* sql)
{
    Statement query(connection, sql);
    if (!query.next()) throw std::runtime_error("Не удалось прочитать параметры базы");
    return query.integer(0);
}

void addBudgetsTable(Connection& connection)
{
    connection.exec(R"SQL(
CREATE TABLE budgets(
 position INTEGER PRIMARY KEY,
 category_id INTEGER NOT NULL REFERENCES categories(id),
 year INTEGER NOT NULL CHECK(year BETWEEN 1 AND 9999),
 month INTEGER NOT NULL CHECK(month BETWEEN 1 AND 12),
 limit_cents INTEGER NOT NULL CHECK(typeof(limit_cents)='integer' AND limit_cents>0),
 UNIQUE(category_id,year,month));
PRAGMA user_version=2;
)SQL");
}

void addImportsTables(Connection& connection)
{
    connection.exec(R"SQL(
CREATE TABLE imported_files(position INTEGER PRIMARY KEY, contents TEXT NOT NULL UNIQUE);
CREATE TABLE pending_operations(
 position INTEGER PRIMARY KEY, year INTEGER NOT NULL, month INTEGER NOT NULL, day INTEGER NOT NULL,
 description TEXT NOT NULL, amount INTEGER NOT NULL CHECK(typeof(amount)='integer' AND amount<>0),
 account_id INTEGER NOT NULL REFERENCES accounts(id), category_id INTEGER REFERENCES categories(id),
 source_name TEXT NOT NULL);
PRAGMA user_version=3;
)SQL");
}

void addDuplicateHistoryTable(Connection& connection)
{
    connection.exec(R"SQL(
CREATE TABLE duplicate_history(
 year INTEGER NOT NULL, month INTEGER NOT NULL, day INTEGER NOT NULL,
 description TEXT NOT NULL, amount INTEGER NOT NULL, account_name TEXT NOT NULL,
 observed INTEGER NOT NULL CHECK(typeof(observed)='integer' AND observed>0),
 rejected INTEGER NOT NULL CHECK(typeof(rejected)='integer' AND rejected>=0 AND rejected<=observed),
 PRIMARY KEY(year,month,day,description,amount,account_name));
PRAGMA user_version=4;
)SQL");
}

void checkSchema(Connection& connection, bool allowCreate)
{
    const auto id = scalar(connection, "PRAGMA application_id");
    const auto version = scalar(connection, "PRAGMA user_version");
    if (id == applicationId && version == schemaVersion) return;
    if (id == applicationId && version >= 1 && version <= 3)
    {
        // Чтение старой базы не меняет её. Обновление входит в транзакцию save.
        if (allowCreate)
        {
            if (version == 1) addBudgetsTable(connection);
            if (version < 3) addImportsTables(connection);
            addDuplicateHistoryTable(connection);
        }
        return;
    }
    if (!allowCreate || id != 0 || version != 0
        || scalar(connection, "SELECT count(*) FROM sqlite_master WHERE name NOT LIKE 'sqlite_%'") != 0)
        throw std::runtime_error("Это не база анализатора поддерживаемой версии; файл не изменён");
    connection.exec(R"SQL(
CREATE TABLE accounts(
 id INTEGER PRIMARY KEY, name TEXT NOT NULL UNIQUE CHECK(length(name)>0));
CREATE TABLE categories(
 id INTEGER PRIMARY KEY, name TEXT NOT NULL CHECK(length(name)>0),
 type INTEGER NOT NULL CHECK(type IN (0,1)), UNIQUE(name,type));
CREATE TABLE transactions(
 id INTEGER PRIMARY KEY, year INTEGER NOT NULL CHECK(year BETWEEN 1 AND 9999),
 month INTEGER NOT NULL CHECK(month BETWEEN 1 AND 12), day INTEGER NOT NULL CHECK(day BETWEEN 1 AND 31),
 description TEXT NOT NULL CHECK(length(description)>0),
 amount INTEGER NOT NULL CHECK(typeof(amount)='integer' AND amount<>0),
 account_id INTEGER NOT NULL REFERENCES accounts(id), category_id INTEGER REFERENCES categories(id));
CREATE TABLE categorization_rules(
 position INTEGER PRIMARY KEY, kind INTEGER NOT NULL CHECK(kind IN (0,1)),
 pattern TEXT NOT NULL CHECK(length(pattern)>0), category_id INTEGER NOT NULL REFERENCES categories(id));
PRAGMA application_id=1346715905;
PRAGMA user_version=1;
)SQL");
    addBudgetsTable(connection);
    addImportsTables(connection);
    addDuplicateHistoryTable(connection);
}

int categoryCode(domain::CategoryType type)
{
    if (type == domain::CategoryType::Income) return 0;
    if (type == domain::CategoryType::Expense) return 1;
    throw std::invalid_argument("Неизвестный тип категории");
}
domain::CategoryType categoryType(std::int64_t value)
{
    if (value == 0) return domain::CategoryType::Income;
    if (value == 1) return domain::CategoryType::Expense;
    throw std::runtime_error("Повреждена база: неизвестный тип категории");
}
int datePart(std::int64_t value)
{
    if (value < 0 || value > 9999) throw std::runtime_error("Повреждена дата в базе");
    return static_cast<int>(value);
}
}

SqliteStorage::SqliteStorage(std::filesystem::path path) : path_(std::move(path))
{
    if (path_.empty() || path_ == ":memory:")
        throw std::invalid_argument("Укажите путь к файлу базы SQLite");
}

void SqliteStorage::save(const application::AppState& state)
{
    Connection connection(path_, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE); // Открывает базу для записи и разрешает создать отсутствующий файл.
    connection.exec("PRAGMA foreign_keys=ON");
    AtomicTransaction transaction(connection, true);
    checkSchema(connection, true); // Проверяет принадлежность базы анализатору; создаёт таблицы или обновляет поддерживаемую старую схему.
    // Удаление и запись входят в одну транзакцию: старый снимок не теряется при ошибке.
    connection.exec("DELETE FROM duplicate_history; DELETE FROM imported_files; DELETE FROM pending_operations; DELETE FROM budgets; DELETE FROM categorization_rules; DELETE FROM transactions; DELETE FROM categories; DELETE FROM accounts;");
    Statement accountInsert(connection, "INSERT INTO accounts(id,name) VALUES(?,?)");
    Statement categoryInsert(connection, "INSERT INTO categories(id,name,type) VALUES(?,?,?)");
    std::map<std::string, std::int64_t> accounts;
    std::map<std::pair<std::string, int>, std::int64_t> categories;
    auto accountId = [&](const domain::Account& account)
    {
        const auto found = accounts.find(account.name());
        if (found != accounts.end()) return found->second;

                const auto id = static_cast<std::int64_t>(accounts.size()) + 1;
        accountInsert.integer(1, id); accountInsert.text(2, account.name()); accountInsert.execute();
        accounts.emplace(account.name(), id);
        return id;
    };
    auto categoryId = [&](const domain::Category& category)
    {
        const auto key = std::make_pair(category.name(), categoryCode(category.type()));
        const auto found = categories.find(key);
        if (found != categories.end()) return found->second;
        const auto id = static_cast<std::int64_t>(categories.size()) + 1;
        categoryInsert.integer(1, id); categoryInsert.text(2, key.first);
        categoryInsert.integer(3, key.second); categoryInsert.execute();
        categories.emplace(key, id);
        return id;
    };
    Statement operation(connection, "INSERT INTO transactions VALUES(?,?,?,?,?,?,?,?)"); // Готовит запись операции; цикл ниже заполнит восемь параметров.
    std::int64_t position = 0;
    for (const auto& item : state.transactions)
    {
        operation.integer(1, ++position);
        operation.integer(2, item.date().year()); operation.integer(3, item.date().month());
        operation.integer(4, item.date().day()); operation.text(5, item.description());
        operation.integer(6, item.amountCents()); operation.integer(7, accountId(item.account()));
        if (item.hasCategory()) operation.integer(8, categoryId(*item.category()));
        else operation.null(8); // Отсутствие категории записывается SQL-значением NULL, а не названием «Без категории».
        operation.execute(); // Через next() вызывает sqlite3_step(): здесь выполняется INSERT текущей операции.
    }
    Statement rule(connection, "INSERT INTO categorization_rules VALUES(?,?,?,?)");
    position = 0;
    for (const auto& item : state.rules)
    {
        item.createRule(); // Проверяем в том числе неизвестный вид и пустой текст.
        rule.integer(1, ++position);
        rule.integer(2, item.kind == application::RuleKind::Keyword ? 0 : 1);
        rule.text(3, item.text); rule.integer(4, categoryId(item.category)); rule.execute();
    }
    Statement budget(connection, "INSERT INTO budgets(position,category_id,year,month,limit_cents) VALUES(?,?,?,?,?)");
    position = 0;
    for (const auto& item : state.budgets)
    {
        budget.integer(1, ++position);
        budget.integer(2, categoryId(item.category()));
        budget.integer(3, item.year()); budget.integer(4, item.month());
        budget.integer(5, item.limitCents()); budget.execute();
    }
    Statement imported(connection, "INSERT INTO imported_files(position,contents) VALUES(?,?)");
    position = 0;
    for (const auto& contents : state.importedContents)
    { imported.integer(1, ++position); imported.text(2, contents); imported.execute(); }
    Statement pending(connection, "INSERT INTO pending_operations VALUES(?,?,?,?,?,?,?,?,?)");
    position = 0;
    for (const auto& item : state.pending)
    {
        const auto& t = item.transaction;
        pending.integer(1, ++position); pending.integer(2, t.date().year());
        pending.integer(3, t.date().month()); pending.integer(4, t.date().day());
        pending.text(5, t.description()); pending.integer(6, t.amountCents());
        pending.integer(7, accountId(t.account()));
        if (t.hasCategory()) pending.integer(8, categoryId(*t.category())); else pending.null(8);
        pending.text(9, item.sourceName); pending.execute();
    }
    Statement history(connection, "INSERT INTO duplicate_history VALUES(?,?,?,?,?,?,?,?)");
    for (const auto& entry : state.duplicateHistory)
    {
        const auto& key = entry.first;
        // Проверяем предметные поля ключа теми же конструкторами, что и операции.
        const domain::Transaction valid(domain::Date(std::get<0>(key), std::get<1>(key), std::get<2>(key)),
            std::get<3>(key), std::get<4>(key), domain::Account(std::get<5>(key)));
        history.integer(1, std::get<0>(key)); history.integer(2, std::get<1>(key));
        history.integer(3, std::get<2>(key)); history.text(4, std::get<3>(key));
        history.integer(5, std::get<4>(key)); history.text(6, std::get<5>(key));
        history.integer(7, entry.second.observed); history.integer(8, entry.second.rejected);
        history.execute();
    }
    transaction.commit();
}

application::AppState SqliteStorage::load() const
{
    // Без CREATE: опечатка в пути не создаёт пустую базу вместо старых данных.
    Connection connection(path_, SQLITE_OPEN_READONLY); // Загрузка открывает только существующий файл и только для чтения.
    AtomicTransaction transaction(connection, false);
    checkSchema(connection, false);
    Statement integrity(connection, "PRAGMA quick_check");
    if (!integrity.next() || integrity.text(0) != "ok")
        throw std::runtime_error("Проверка целостности базы не пройдена");
    Statement references(connection, "PRAGMA foreign_key_check");
    if (references.next()) throw std::runtime_error("Повреждены связи таблиц в базе");

    std::map<std::int64_t, domain::Account> accounts;
    Statement accountQuery(connection, "SELECT id,name FROM accounts");
    while (accountQuery.next()) accounts.emplace(accountQuery.integer(0), domain::Account(accountQuery.text(1)));
    std::map<std::int64_t, domain::Category> categories;
    Statement categoryQuery(connection, "SELECT id,name,type FROM categories");
    while (categoryQuery.next()) categories.emplace(categoryQuery.integer(0),
        domain::Category(categoryQuery.text(1), categoryType(categoryQuery.integer(2))));
    application::AppState result;
    Statement operation(connection,
        "SELECT year,month,day,description,amount,account_id,category_id FROM transactions ORDER BY id");
    while (operation.next()) // Получает строки SELECT по очереди и восстанавливает объекты Transaction в памяти.
    {
        std::optional<domain::Category> category;
        if (!operation.isNull(6)) category = categories.at(operation.integer(6));
        result.transactions.emplace_back(domain::Date(datePart(operation.integer(0)),
            datePart(operation.integer(1)), datePart(operation.integer(2))),
            operation.text(3), operation.integer(4), accounts.at(operation.integer(5)), category);
    }
    Statement rule(connection,
        "SELECT kind,pattern,category_id FROM categorization_rules ORDER BY position");
    while (rule.next())
    {
        const auto kind = rule.integer(0);
        if (kind != 0 && kind != 1) throw std::runtime_error("Повреждена база: неизвестный вид правила");
        application::RuleDefinition definition{kind == 0 ? application::RuleKind::Keyword
            : application::RuleKind::ExactDescription, rule.text(1), categories.at(rule.integer(2))};
        definition.createRule();
        result.rules.push_back(std::move(definition));
    }
    if (scalar(connection, "PRAGMA user_version") >= 2)
    {
        Statement budgets(connection, "SELECT category_id,year,month,limit_cents FROM budgets ORDER BY position");
        while (budgets.next())
            result.budgets.emplace_back(categories.at(budgets.integer(0)),
                datePart(budgets.integer(1)), datePart(budgets.integer(2)), budgets.integer(3));
    }
    if (scalar(connection, "PRAGMA user_version") >= 3)
    {
        Statement files(connection, "SELECT contents FROM imported_files ORDER BY position");
        while (files.next()) result.importedContents.push_back(files.text(0));
        Statement pending(connection, "SELECT year,month,day,description,amount,account_id,category_id,source_name FROM pending_operations ORDER BY position");
        while (pending.next())
        {
            std::optional<domain::Category> category;
            if (!pending.isNull(6)) category = categories.at(pending.integer(6));
            result.pending.push_back({domain::Transaction(domain::Date(datePart(pending.integer(0)),
                datePart(pending.integer(1)), datePart(pending.integer(2))), pending.text(3), pending.integer(4),
                accounts.at(pending.integer(5)), category), pending.text(7)});
        }
    }
    if (scalar(connection, "PRAGMA user_version") >= 4)
    {
        Statement history(connection, "SELECT year,month,day,description,amount,account_name,observed,rejected FROM duplicate_history");
        while (history.next())
        {
            const domain::Transaction valid(domain::Date(datePart(history.integer(0)),
                datePart(history.integer(1)), datePart(history.integer(2))),
                history.text(3), history.integer(4), domain::Account(history.text(5)));
            const auto observed = history.integer(6), rejected = history.integer(7);
            if (observed <= 0 || rejected < 0 || rejected > observed)
                throw std::runtime_error("Повреждена история проверки повторов");
            if (!result.duplicateHistory.emplace(application::operationKey(valid),
                application::DuplicateHistory{observed, rejected}).second)
                throw std::runtime_error("Повторяющийся ключ истории импорта");
        }
    }
    else application::upgradeDuplicateHistory(result); // StatementMerger.cpp восстанавливает историю повторов старой базы в памяти.
    transaction.commit();
    return result;
}
}
