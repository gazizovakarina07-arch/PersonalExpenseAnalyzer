#pragma once

#include "personal_expense/application/AppState.h"
#include "personal_expense/application/ImportResult.h"
#include <QMainWindow>
#include <QString>
#include <QList>
#include <optional>

class QLabel;
class QPushButton;
class QListWidget;

namespace personal_expense::gui
{
class OverviewPage;
class TransactionsPage;
class BudgetsPage;
class UnusualExpensesPage;
// Окно хранит снимок и передаёт сохраняемые изменения прикладному OperationEditor.
class MainWindow : public QMainWindow
{
public:
    explicit MainWindow(QWidget* parent = nullptr);

private:
    void loadSavedData();
    void editCategory(qulonglong sourceIndex, bool createRule);
    void manageRules();
    void refreshViews();
    void importStatement();
    void exportStatement();
    void showImportErrors();
    void saveBudget(const domain::Budget* existing = nullptr);
    void removeBudget(qulonglong sourceIndex);
    void resolveDuplicates(QList<qulonglong> indices, bool keep);
    void updateDuplicateStatus();

    // nullopt — загрузка не удалась; пустой AppState — данных ещё нет.
    std::optional<application::AppState> state_;
    OverviewPage* overview_ = nullptr;
    TransactionsPage* transactionsPage_ = nullptr;
    BudgetsPage* budgetsPage_ = nullptr;
    UnusualExpensesPage* unusualPage_ = nullptr;
    QLabel* dataStatus_ = nullptr;
    QPushButton* retryButton_ = nullptr;
    QPushButton* errorDetailsButton_ = nullptr;
    QString loadError_;
    QPushButton* importButton_ = nullptr;
    QPushButton* exportButton_ = nullptr;
    QPushButton* importErrorsButton_ = nullptr;
    QListWidget* navigation_ = nullptr;
    std::vector<application::ImportError> importErrors_;
};
}
