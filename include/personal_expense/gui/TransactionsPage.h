#pragma once
#include "personal_expense/gui/TransactionsTableModel.h"
#include <QWidget>
#include <QList>

class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;
class QCheckBox;
class QTableView;

namespace personal_expense::gui
{
class TransactionsPage : public QWidget
{
    Q_OBJECT
public:
    explicit TransactionsPage(QWidget* parent = nullptr);
    void setTransactions(const std::vector<domain::Transaction>* transactions,
        const std::vector<application::PendingOperation>* pending = nullptr);
    void showDuplicateReview();
    void setFilter(const ViewFilter& filter);
    ViewFilter filter() const;

signals:
    void filterChanged();
    void categoryActionRequested(qulonglong sourceIndex, bool createRule);
    void manageRulesRequested();
    void duplicatesActionRequested(QList<qulonglong> indices, bool keep);

private:
    void changeMonth(int offset);
    void refresh();
    CategoryFilter categoryFilter() const;
    QList<qulonglong> selectedDuplicates() const;
    const std::vector<domain::Transaction>* transactions_ = nullptr;
    const std::vector<application::PendingOperation>* pending_ = nullptr;
    TransactionsTableModel* model_ = nullptr;
    QComboBox* month_ = nullptr;
    QSpinBox* year_ = nullptr;
    QComboBox* account_ = nullptr;
    QComboBox* kind_ = nullptr;
    QComboBox* category_ = nullptr;
    QLabel* status_ = nullptr;
    QPushButton* previous_ = nullptr;
    QPushButton* next_ = nullptr;
    QCheckBox* reviewOnly_ = nullptr;
    QTableView* table_ = nullptr;
    QPushButton* keepDuplicate_ = nullptr;
    QPushButton* skipDuplicate_ = nullptr;
};
}
