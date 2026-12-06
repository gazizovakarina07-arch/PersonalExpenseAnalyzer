# Фактическая архитектура PersonalExpenseAnalyzer

Актуально на 2026-12-06. Основной интерфейс — Qt Widgets. Консольные меню и печать
отчёта удалены из main; версия с ними находится в ветке with-console (41c816d).
Здесь описаны существующие компоненты, а первоначальные решения сохранены в DECISIONS.md.

## Зависимости и запуск

```mermaid
flowchart TD
    Main[gui/main.cpp: QApplication] --> Window[MainWindow: AppState и действия]
    Window --> Pages[OverviewPage / TransactionsPage / BudgetsPage / UnusualExpensesPage]
    Window --> Services[StatementImportService / OperationEditor / BudgetEditor]
    Window --> SQL[SqliteStorage]
    Services --> Core[Предметная модель и расчёты]
    Services --> Storage[Storage: контракт записи]
    SQL -. реализует .-> Storage
    Pages --> Reports[ReportGenerator / BudgetCalculator / UnusualExpenseDetector]
    Pages --> Format[MoneyFormatter: formatMoney]
    Window --> Export[ExportDialog / CsvStatementExporter]
```

`src/gui/main.cpp` создаёт QApplication и MainWindow и запускает цикл событий.
MainWindow создаёт четыре страницы, получает путь базы через AppPaths и загружает
снимок через SqliteStorage. Страницы получают данные для чтения; сигналы отправляют
действия окну. Год, месяц и счёт синхронизируются между страницами; категория и вид
операции — локальные фильтры таблицы. Период обзора сохраняется через QSettings.

## Модель и расчёты

`domain` содержит Account, Category, Date, Transaction, Budget и правила
CategorizationRule, KeywordCategorizationRule, ExactDescriptionRule.
Денежные суммы — int64_t в копейках. Date и предметные конструкторы проверяют данные.
Transaction содержит дату, описание, сумму, счёт и optional<Category>.

`application/Report.h` хранит итоги одного месяца: число операций, доход, положительную
величину расходов, разницу и два набора CategoryTotals. Внутри набора map связывает
имя категории с суммой; неизвестные операции учитываются отдельно.
ReportGenerator рассчитывает эти поля и проверяет переполнение. Он не читает SQL/CSV,
не классифицирует операции и не отображает результат. При выборе отдельного счёта
OverviewPage отбирает его операции до вызова генератора.

BudgetCalculator рассчитывает расходы/остаток/превышение по текущим операциям
всех счетов. UnusualExpenseDetector проверяет порог 20 000 ₽ и отклонение от медианы.
Критерии и ограничения описаны в RUNNING.md и GUI.md.

## Состояние и изменения

AppState хранит все принятые transactions, пользовательские rules, budgets,
историю исходного содержимого CSV importedContents и кандидатов pending.
Счета и категории входят в операции/настройки; отдельного редактируемого каталога нет.

StatementImportService читает CSV, вызывает CsvStatementImporter и mergeStatement,
сохраняет дополненный снимок через Storage и только затем заменяет AppState в памяти.
OperationEditor и BudgetEditor также сохраняют подготовленную копию до изменения
текущего состояния. Ошибка записи оставляет старые значения. Новое точное правило
ставится первым, меняет выбранную операцию и используется для новых импортов;
массового пересчёта прежних операций при редактировании правил нет.

## Внешние форматы и хранение

StatementImporter и Storage задают абстрактные контракты. Реализации:
CsvStatementImporter и SqliteStorage. CSV из четырёх столбцов категоризируется,
пять столбцов сохраняют категории файла. Стандартные правила встраиваются CMake
из data/default_rules.txt. Пользовательские правила проверяются раньше стандартных.

SqliteStorage читает снимок целиком и сохраняет все таблицы одной транзакцией.
Схема 3 и совместимость со схемами 1/2 сохранены, SQL находится в SqliteStorage.cpp.
На Windows используется winsqlite3, на других платформах — пакет SQLite3.
При загрузке проверяются версия, целостность и предметные инварианты.

ExportDialog создаёт снимок принятого месяца/счёта, CsvStatementExporter записывает
новый UTF-8 CSV с категориями. Файлы не заменяются; SQLite при экспорте не изменяется.
CSV не содержит правил, бюджетов и pending. Разрешение совпадений в GUI ещё отложено.

## Представление денег и сборка

В src/presentation остался MoneyFormatter.cpp с функцией formatMoney, объявленной
в одноимённом заголовке. Она превращает целые копейки в строку с запятой и пробелами,
не добавляет валюту и не меняет значение суммы. Консольных printReport/printCategories нет.
OverviewPage и CategoryTotalsWidget отображают Report напрямую в виджетах.

CMake собирает expense_core, отдельную библиотеку expense_formatting и, по умолчанию,
PersonalExpenseAnalyzerGui. expense_core не зависит от Qt и форматирования интерфейса.
GUI=OFF позволяет собрать ядро и тесты без Qt; BUILD_TESTING=OFF отключает тесты.

## Проверки и ограничения

Тесты вызывают модель, сервисы и инфраструктуру напрямую, используя временные базы.
ApplicationWorkflowTests проверяет импорт, ручные категории, правила, бюджет,
повторную загрузку, пересечения файлов, отчёт, необычные расходы и экспорт с обратным
импортом. MoneyFormatterTests проверяет точный вывод и крайние int64_t.
GuiTableTests запускает Qt offscreen с изолированными QSettings и проверяет страницы,
фильтры и диалоги. Он не заменяет ручную проверку внешнего вида/системного выбора файла.

Все операции загружаются в память; расчёты и SQL выполняются синхронно. Оптимизация
больших объёмов, переработка совпадений и перенос на macOS остаются отдельными задачами.
