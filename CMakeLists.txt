# Проект C++17: графическое приложение, общее ядро и автоматические тесты.
cmake_minimum_required(VERSION 3.20)
project(PersonalExpenseAnalyzer LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
    # Русские строки во всех исходных файлах проекта.
    add_compile_options(/utf-8)
endif()

# Справочник встраивается в библиотеку и не зависит от рабочей папки приложения.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS data/default_rules.txt)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/data/default_rules.txt" DEFAULT_RULES_TEXT)
configure_file(data/DefaultRulesData.h.in generated/DefaultRulesData.h @ONLY)

add_library(expense_core STATIC
    src/domain/Account.cpp
    src/domain/Budget.cpp
    src/domain/MatchingText.cpp
    src/domain/Category.cpp
    src/domain/Date.cpp
    src/domain/Transaction.cpp
    src/domain/KeywordCategorizationRule.cpp
    src/domain/ExactDescriptionRule.cpp
    src/application/DefaultRules.cpp
    src/application/TransactionCategorizer.cpp
    src/application/RuleDefinition.cpp
    src/application/ReportGenerator.cpp
    src/application/BudgetCalculator.cpp
    src/application/BudgetEditor.cpp
    src/application/UnusualExpenseDetector.cpp
    src/application/StatementMerger.cpp
    src/application/OperationEditor.cpp
    src/application/StatementImportService.cpp
    src/infrastructure/StatementImporter.cpp
    src/infrastructure/CsvStatementExporter.cpp
    src/infrastructure/SqliteStorage.cpp
    src/infrastructure/AppPaths.cpp
)
target_include_directories(expense_core
    PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated"
    PUBLIC include
)
if(WIN32)
    target_link_libraries(expense_core PRIVATE winsqlite3)
else()
    # Подготовка к переносу; macOS ещё не проверена.
    find_package(SQLite3 REQUIRED)
    target_link_libraries(expense_core PRIVATE SQLite::SQLite3)
endif()

# Форматирование представления не зависит от Qt, SQL и расчёта отчёта.
add_library(expense_formatting STATIC src/presentation/MoneyFormatter.cpp)
target_include_directories(expense_formatting PUBLIC include)

# GUI — единственное пользовательское приложение. OFF оставляет ядро и тесты без Qt.
option(PERSONAL_EXPENSE_BUILD_GUI "Build the Qt Widgets desktop application" ON)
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
    )
    target_link_libraries(PersonalExpenseAnalyzerGui PRIVATE expense_core expense_formatting Qt6::Widgets)
    set_target_properties(PersonalExpenseAnalyzerGui PROPERTIES
        AUTOMOC TRUE
        WIN32_EXECUTABLE TRUE
        MACOSX_BUNDLE TRUE
    )
    # Подготовка папки приложения с библиотеками и плагинами Qt.
    install(TARGETS PersonalExpenseAnalyzerGui BUNDLE DESTINATION . RUNTIME DESTINATION bin)
    qt_generate_deploy_app_script(TARGET PersonalExpenseAnalyzerGui
        OUTPUT_SCRIPT gui_deploy_script NO_UNSUPPORTED_PLATFORM_ERROR)
    install(SCRIPT ${gui_deploy_script})
endif()

# BUILD_TESTING=OFF позволяет собрать только приложение/библиотеки.
include(CTest)
if(BUILD_TESTING)
    # Вспомогательная функция регистрирует отдельную программу проверки ядра.
    function(add_core_test target source)
        add_executable(${target} ${source})
        target_link_libraries(${target} PRIVATE expense_core)
        add_test(NAME ${target} COMMAND ${target} ${ARGN})
    endfunction()
    add_core_test(statement_import_service_tests tests/StatementImportServiceTests.cpp)
    add_core_test(statement_merger_tests tests/StatementMergerTests.cpp)
    add_core_test(unusual_expense_tests tests/UnusualExpenseTests.cpp)
    add_core_test(budget_calculator_tests tests/BudgetCalculatorTests.cpp)
    add_core_test(budget_tests tests/BudgetTests.cpp)
    add_core_test(expanded_rules_tests tests/ExpandedRulesTests.cpp)
    add_core_test(account_tests tests/AccountTests.cpp)
    add_core_test(category_tests tests/CategoryTests.cpp)
    add_core_test(date_tests tests/DateTests.cpp)
    add_core_test(transaction_tests tests/TransactionTests.cpp)
    add_core_test(keyword_rule_tests tests/KeywordCategorizationRuleTests.cpp)
    add_core_test(exact_rule_tests tests/ExactDescriptionRuleTests.cpp)
    add_core_test(categorizer_tests tests/TransactionCategorizerTests.cpp)
    add_core_test(csv_import_tests tests/StatementImporterTests.cpp
        "${CMAKE_CURRENT_SOURCE_DIR}/data/demo_statement.csv")
    add_core_test(report_tests tests/ReportTests.cpp)
    add_core_test(storage_tests tests/SqliteStorageTests.cpp)
    if(WIN32)
        target_link_libraries(storage_tests PRIVATE winsqlite3)
    else()
        target_link_libraries(storage_tests PRIVATE SQLite::SQLite3)
    endif()
    add_core_test(csv_export_tests tests/CsvExportTests.cpp)
    add_core_test(application_workflow_tests tests/ApplicationWorkflowTests.cpp)

    add_executable(money_formatter_tests tests/MoneyFormatterTests.cpp)
    target_link_libraries(money_formatter_tests PRIVATE expense_formatting)
    add_test(NAME money_formatter_tests COMMAND money_formatter_tests)

    if(PERSONAL_EXPENSE_BUILD_GUI)
        add_executable(gui_table_tests
            tests/GuiTableTests.cpp
            src/gui/MainWindow.cpp
            include/personal_expense/gui/MainWindow.h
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
        )
        set_target_properties(gui_table_tests PROPERTIES AUTOMOC TRUE)
        target_link_libraries(gui_table_tests PRIVATE expense_core expense_formatting Qt6::Widgets)
        add_test(NAME gui_table_tests COMMAND "${CMAKE_COMMAND}"
            "-DTEST_EXE=$<TARGET_FILE:gui_table_tests>"
            "-DQT_BIN=$<TARGET_FILE_DIR:Qt6::Core>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/GuiTableTests.cmake")
    endif()
endif()
