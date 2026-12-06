# Минимальная версия CMake, необходимая для проекта.
cmake_minimum_required(VERSION 3.20)

# Название проекта и используемый язык программирования.
project(PersonalExpenseAnalyzer LANGUAGES CXX)

# Все цели проекта компилируются по стандарту C++17.
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Читаемый справочник встраивается в программу: запуск не зависит от рабочей папки.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS data/default_rules.txt)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/data/default_rules.txt" DEFAULT_RULES_TEXT)
configure_file(data/DefaultRulesData.h.in generated/DefaultRulesData.h @ONLY)

# Статическая библиотека с предметной логикой приложения.
#
# Здесь перечисляются все файлы .cpp,
# из которых должна состоять библиотека expense_core.
add_library(expense_core STATIC
    src/domain/Account.cpp
    src/domain/Budget.cpp
    src/domain/MatchingText.cpp
    src/application/DefaultRules.cpp
    src/domain/Category.cpp
    src/domain/Date.cpp
    src/domain/Transaction.cpp
    src/domain/KeywordCategorizationRule.cpp
    src/domain/ExactDescriptionRule.cpp
    src/application/TransactionCategorizer.cpp
    src/application/RuleDefinition.cpp
    src/application/ReportGenerator.cpp
    src/application/BudgetCalculator.cpp
    src/application/BudgetEditor.cpp
    src/application/UnusualExpenseDetector.cpp
    src/application/StatementMerger.cpp
    src/application/OperationEditor.cpp
    src/application/StatementImportService.cpp
    src/infrastructure/CsvStatementImporter.cpp
    src/infrastructure/CsvStatementExporter.cpp
    src/infrastructure/SqliteStorage.cpp
    src/infrastructure/AppPaths.cpp
)
# Папка с открытыми заголовочными файлами библиотеки.
# PUBLIC передаёт этот путь приложению и тестам,
# которые подключают expense_core.
target_include_directories(expense_core
    PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated"
    PUBLIC
        include
)

# Основное консольное приложение.
if(WIN32)
    # Путь и архитектуру Windows SDK выбирает генератор Visual Studio.
    target_link_libraries(expense_core PRIVATE winsqlite3)
else()
    # Подготовка к переносу; реальная сборка macOS ещё не проверена.
    find_package(SQLite3 REQUIRED)
    target_link_libraries(expense_core PRIVATE SQLite::SQLite3)
endif()

# Основное консольное приложение.
add_executable(PersonalExpenseAnalyzer
    src/presentation/main.cpp
    src/presentation/ReportPrinter.cpp
    src/presentation/ConsoleMenu.cpp
    src/presentation/BudgetMenu.cpp
)

# Приложение использует предметную библиотеку expense_core.
target_link_libraries(PersonalExpenseAnalyzer
    PRIVATE
        expense_core
)

# GUI включается явно: консоль и тесты можно собирать без установки Qt.
option(PERSONAL_EXPENSE_BUILD_GUI "Build the Qt Widgets desktop application" OFF)
if(PERSONAL_EXPENSE_BUILD_GUI)
    find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets)
    qt_add_executable(PersonalExpenseAnalyzerGui
        src/gui/main.cpp
        src/gui/MainWindow.cpp
        include/personal_expense/gui/MainWindow.h
        src/gui/OverviewPage.cpp
        include/personal_expense/gui/OverviewPage.h
        src/gui/CategoryTotalsWidget.cpp
        include/personal_expense/gui/CategoryTotalsWidget.h
        src/gui/TransactionsPage.cpp
        include/personal_expense/gui/TransactionsPage.h
        src/gui/TransactionsTableModel.cpp
        include/personal_expense/gui/TransactionsTableModel.h
        include/personal_expense/gui/ViewFilter.h
        src/gui/CategoryDialog.cpp
        include/personal_expense/gui/CategoryDialog.h
        src/gui/RulesDialog.cpp
        include/personal_expense/gui/RulesDialog.h
        src/gui/ImportErrorsDialog.cpp
        include/personal_expense/gui/ImportErrorsDialog.h
        src/gui/ExportDialog.cpp
        include/personal_expense/gui/ExportDialog.h
        src/gui/BudgetsPage.cpp
        include/personal_expense/gui/BudgetsPage.h
        src/gui/BudgetDialog.cpp
        include/personal_expense/gui/BudgetDialog.h
        src/gui/UnusualExpensesPage.cpp
        include/personal_expense/gui/UnusualExpensesPage.h
        src/presentation/ReportPrinter.cpp
    )
    target_link_libraries(PersonalExpenseAnalyzerGui PRIVATE expense_core Qt6::Widgets)
    set_target_properties(PersonalExpenseAnalyzerGui PROPERTIES
        AUTOMOC TRUE
        WIN32_EXECUTABLE TRUE
        MACOSX_BUNDLE TRUE
    )
    if(MSVC)
        target_compile_options(PersonalExpenseAnalyzerGui PRIVATE /utf-8)
    endif()

    # Подготовка папки приложения: exe вместе с библиотеками и плагинами Qt.
    install(TARGETS PersonalExpenseAnalyzerGui
        BUNDLE DESTINATION .
        RUNTIME DESTINATION bin
    )
    qt_generate_deploy_app_script(
        TARGET PersonalExpenseAnalyzerGui
        OUTPUT_SCRIPT gui_deploy_script
        NO_UNSUPPORTED_PLATFORM_ERROR
    )
    install(SCRIPT ${gui_deploy_script})
endif()

# Включение поддержки автоматических тестов CTest.
enable_testing()
add_executable(statement_import_service_tests tests/StatementImportServiceTests.cpp)
target_link_libraries(statement_import_service_tests PRIVATE expense_core)
if(MSVC)
    target_compile_options(statement_import_service_tests PRIVATE /utf-8)
endif()
add_test(NAME statement_import_service_tests COMMAND statement_import_service_tests)
if(PERSONAL_EXPENSE_BUILD_GUI)
    add_executable(gui_table_tests
        tests/GuiTableTests.cpp
        src/gui/UnusualExpensesPage.cpp
        include/personal_expense/gui/UnusualExpensesPage.h
        src/gui/BudgetsPage.cpp
        include/personal_expense/gui/BudgetsPage.h
        src/gui/BudgetDialog.cpp
        src/gui/ImportErrorsDialog.cpp
        src/gui/ExportDialog.cpp
        src/gui/CategoryDialog.cpp
        src/gui/RulesDialog.cpp
        src/gui/TransactionsTableModel.cpp
        src/gui/TransactionsPage.cpp
        include/personal_expense/gui/TransactionsPage.h
        src/gui/OverviewPage.cpp
        include/personal_expense/gui/OverviewPage.h
        src/gui/CategoryTotalsWidget.cpp
        src/presentation/ReportPrinter.cpp
    )
    set_target_properties(gui_table_tests PROPERTIES AUTOMOC TRUE)
    target_link_libraries(gui_table_tests PRIVATE expense_core Qt6::Widgets)
    if(MSVC)
        target_compile_options(gui_table_tests PRIVATE /utf-8)
    endif()
    add_test(NAME gui_table_tests COMMAND "${CMAKE_COMMAND}"
        "-DTEST_EXE=$<TARGET_FILE:gui_table_tests>"
        "-DQT_BIN=$<TARGET_FILE_DIR:Qt6::Core>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/GuiTableTests.cmake")
endif()
add_executable(statement_merger_tests tests/StatementMergerTests.cpp)
target_link_libraries(statement_merger_tests PRIVATE expense_core)
add_test(NAME statement_merger_tests COMMAND statement_merger_tests)
if(MSVC)
    target_compile_options(statement_merger_tests PRIVATE /utf-8)
endif()
add_executable(unusual_expense_tests tests/UnusualExpenseTests.cpp)
target_link_libraries(unusual_expense_tests PRIVATE expense_core)
add_test(NAME unusual_expense_tests COMMAND unusual_expense_tests)
if(MSVC)
    target_compile_options(unusual_expense_tests PRIVATE /utf-8)
endif()
add_executable(budget_menu_tests tests/BudgetMenuTests.cpp src/presentation/BudgetMenu.cpp
    src/presentation/ConsoleMenu.cpp src/presentation/ReportPrinter.cpp)
target_link_libraries(budget_menu_tests PRIVATE expense_core)
add_test(NAME budget_menu_tests COMMAND budget_menu_tests)
if(MSVC)
    target_compile_options(budget_menu_tests PRIVATE /utf-8)
endif()
add_executable(budget_calculator_tests tests/BudgetCalculatorTests.cpp)
target_link_libraries(budget_calculator_tests PRIVATE expense_core)
add_test(NAME budget_calculator_tests COMMAND budget_calculator_tests)
if(MSVC)
    target_compile_options(budget_calculator_tests PRIVATE /utf-8)
endif()
add_executable(budget_tests tests/BudgetTests.cpp)
target_link_libraries(budget_tests PRIVATE expense_core)
add_test(NAME budget_tests COMMAND budget_tests)
if(MSVC)
    target_compile_options(budget_tests PRIVATE /utf-8)
endif()
add_executable(expanded_rules_tests tests/ExpandedRulesTests.cpp
    src/presentation/ConsoleMenu.cpp src/presentation/ReportPrinter.cpp src/presentation/BudgetMenu.cpp)
target_link_libraries(expanded_rules_tests PRIVATE expense_core)
add_test(NAME expanded_rules_tests COMMAND expanded_rules_tests)
if(MSVC)
    target_compile_options(expanded_rules_tests PRIVATE /utf-8)
endif()
if(WIN32)
    add_test(NAME rule_reuse_cli_tests COMMAND "${CMAKE_COMMAND}"
        "-DAPP=$<TARGET_FILE:PersonalExpenseAnalyzer>"
        "-DDEMO=${CMAKE_CURRENT_SOURCE_DIR}/data/demo_statement.csv"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/RuleReuseCliTests.cmake")
    add_test(NAME startup_cli_tests COMMAND "${CMAKE_COMMAND}"
        "-DAPP=$<TARGET_FILE:PersonalExpenseAnalyzer>"
        "-DDEMO=${CMAKE_CURRENT_SOURCE_DIR}/data/demo_statement.csv"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/StartupCliTests.cmake")
endif()

# Отдельная исполняемая программа с тестами класса Account.
add_executable(account_tests
    tests/AccountTests.cpp
)

target_link_libraries(account_tests
    PRIVATE
        expense_core
)

add_test(
    NAME account_tests
    COMMAND account_tests
)

# Отдельная исполняемая программа с тестами класса Category.
add_executable(category_tests
    tests/CategoryTests.cpp
)

target_link_libraries(category_tests
    PRIVATE
        expense_core
)

add_test(
    NAME category_tests
    COMMAND category_tests
)

# Отдельная исполняемая программа с тестами класса Date.
add_executable(date_tests
    tests/DateTests.cpp
)

target_link_libraries(date_tests
    PRIVATE
        expense_core
)

add_test(
    NAME date_tests
    COMMAND date_tests
)

# Отдельная исполняемая программа с тестами класса Transaction.
add_executable(transaction_tests
    tests/TransactionTests.cpp
)

# Тесты Transaction используют классы из expense_core:
# Transaction, Date, Account и Category.
target_link_libraries(transaction_tests
    PRIVATE
        expense_core
)

# Регистрируем программу transaction_tests в системе CTest.
add_test(
    NAME transaction_tests
    COMMAND transaction_tests
)

# Компилятору Microsoft явно указывается кодировка UTF-8.
# Настройка задаётся отдельно для каждой компилируемой цели.
# Создаём программу проверки правила по ключевому слову.
add_executable(keyword_rule_tests
    tests/KeywordCategorizationRuleTests.cpp
)

# Подключаем реализацию предметных классов и правила.
target_link_libraries(keyword_rule_tests
    PRIVATE
        expense_core
)

# Позволяем CTest запускать эту программу.
add_test(
    NAME keyword_rule_tests
    COMMAND keyword_rule_tests
)
# Создаём программу проверки точного совпадения описания.
add_executable(exact_rule_tests
    tests/ExactDescriptionRuleTests.cpp
)

# Подключаем библиотеку с реализацией правила.
target_link_libraries(exact_rule_tests
    PRIVATE
        expense_core
)

# Регистрируем тест в CTest.
add_test(
    NAME exact_rule_tests
    COMMAND exact_rule_tests
)
# Проверка совместной работы обработчика и разных видов правил.
add_executable(categorizer_tests tests/TransactionCategorizerTests.cpp)
target_link_libraries(categorizer_tests PRIVATE expense_core)
add_test(NAME categorizer_tests COMMAND categorizer_tests)

add_executable(csv_import_tests tests/CsvStatementImporterTests.cpp)
target_link_libraries(csv_import_tests PRIVATE expense_core)
# Абсолютный путь не зависит от текущей рабочей папки CTest.
add_test(NAME csv_import_tests COMMAND csv_import_tests
    "${CMAKE_CURRENT_SOURCE_DIR}/data/demo_statement.csv")

add_executable(report_tests tests/ReportTests.cpp src/presentation/ReportPrinter.cpp)
target_link_libraries(report_tests PRIVATE expense_core)
add_test(NAME report_tests COMMAND report_tests)
add_test(NAME cli_tests COMMAND "${CMAKE_COMMAND}"
    "-DAPP=$<TARGET_FILE:PersonalExpenseAnalyzer>"
    "-DDEMO=${CMAKE_CURRENT_SOURCE_DIR}/data/demo_statement.csv"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/CliTests.cmake")

add_executable(menu_tests tests/ConsoleMenuTests.cpp
    src/presentation/ConsoleMenu.cpp src/presentation/ReportPrinter.cpp src/presentation/BudgetMenu.cpp)
target_link_libraries(menu_tests PRIVATE expense_core)
add_test(NAME menu_tests COMMAND menu_tests)

add_executable(storage_tests tests/SqliteStorageTests.cpp)
target_link_libraries(storage_tests PRIVATE expense_core)
if(WIN32)
    target_link_libraries(storage_tests PRIVATE winsqlite3)
else()
    target_link_libraries(storage_tests PRIVATE SQLite::SQLite3)
endif()
add_test(NAME storage_tests COMMAND storage_tests)
add_test(NAME persistence_cli_tests COMMAND "${CMAKE_COMMAND}"
    "-DAPP=$<TARGET_FILE:PersonalExpenseAnalyzer>"
    "-DDEMO=${CMAKE_CURRENT_SOURCE_DIR}/data/demo_statement.csv"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/PersistenceCliTests.cmake")

add_executable(csv_export_tests tests/CsvExportTests.cpp)
target_link_libraries(csv_export_tests PRIVATE expense_core)
add_test(NAME csv_export_tests COMMAND csv_export_tests)
add_test(NAME export_cli_tests COMMAND "${CMAKE_COMMAND}"
    "-DAPP=$<TARGET_FILE:PersonalExpenseAnalyzer>"
    "-DDEMO=${CMAKE_CURRENT_SOURCE_DIR}/data/demo_statement.csv"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/ExportCliTests.cmake")

# CLI-импорт теперь читает настройки профиля. Тесты не обращаются к реальному профилю.
set_tests_properties(cli_tests persistence_cli_tests export_cli_tests PROPERTIES
    ENVIRONMENT "LOCALAPPDATA=${CMAKE_CURRENT_BINARY_DIR}/isolated-test-profile")

if(MSVC)
    target_compile_options(csv_export_tests PRIVATE /utf-8)
    target_compile_options(storage_tests PRIVATE /utf-8)
    target_compile_options(menu_tests PRIVATE /utf-8)
    target_compile_options(report_tests PRIVATE /utf-8)
    target_compile_options(csv_import_tests PRIVATE /utf-8)
    target_compile_options(categorizer_tests PRIVATE /utf-8)
    target_compile_options(expense_core
        PRIVATE
            /utf-8
    )

    target_compile_options(PersonalExpenseAnalyzer
        PRIVATE
            /utf-8
    )

    target_compile_options(account_tests
        PRIVATE
            /utf-8
    )

    target_compile_options(category_tests
        PRIVATE
            /utf-8
    )

    target_compile_options(date_tests
        PRIVATE
            /utf-8
    )

    target_compile_options(transaction_tests
        PRIVATE
            /utf-8
    )
    # Русские строки нового теста компилируются как UTF-8.
    target_compile_options(keyword_rule_tests
        PRIVATE
            /utf-8
    )
    # Поддержка русского текста в исходном файле теста.
    target_compile_options(exact_rule_tests
        PRIVATE
            /utf-8
    )
endif()
