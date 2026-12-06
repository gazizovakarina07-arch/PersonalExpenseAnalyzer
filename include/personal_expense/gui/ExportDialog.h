#pragma once
#include "personal_expense/domain/Transaction.h"
#include "personal_expense/gui/ViewFilter.h"
#include <QDialog>
#include <QString>
#include <vector>

class QLabel;
class QLineEdit;
class QPushButton;

namespace personal_expense::gui
{
// Экспортирует отдельную копию выбранного месяца/счёта, не меняя AppState.
class ExportDialog : public QDialog
{
public:
    ExportDialog(const std::vector<domain::Transaction>& transactions,
        ViewFilter filter, QWidget* parent = nullptr);
    std::size_t exportedCount() const { return exportedCount_; }
    QString exportedPath() const;
    void accept() override;

private:
    void chooseFile();
    ViewFilter filter_;
    std::vector<domain::Transaction> selected_;
    QLineEdit* path_ = nullptr;
    QLabel* error_ = nullptr;
    QPushButton* exportButton_ = nullptr;
    std::size_t exportedCount_ = 0;
};
}
