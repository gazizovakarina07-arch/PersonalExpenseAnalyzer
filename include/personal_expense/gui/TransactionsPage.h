#pragma once
#include "personal_expense/gui/TransactionsTableModel.h"
#include <QWidget>

class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;

namespace personal_expense::gui
{
class TransactionsPage : public QWidget
{
    Q_OBJECT
public:
    explicit TransactionsPage(QWidget* parent = nullptr);
    void setTransactions(const std::vector<domain::Transaction>* transactions);
    void setFilter(const ViewFilter& filter);
    ViewFilter filter() const;

signals:
    void filterChanged();
    void categoryActionRequested(qulonglong sourceIndex, bool createRule);
    void manageRulesRequested();

private:
    void changeMonth(int offset);
    void refresh();
    CategoryFilter categoryFilter() const;
    const std::vector<domain::Transaction>* transactions_ = nullptr;
    TransactionsTableModel* model_ = nullptr;
    QComboBox* month_ = nullptr;
    QSpinBox* year_ = nullptr;
    QComboBox* account_ = nullptr;
    QComboBox* kind_ = nullptr;
    QComboBox* category_ = nullptr;
    QLabel* status_ = nullptr;
    QPushButton* previous_ = nullptr;
    QPushButton* next_ = nullptr;
};
}
