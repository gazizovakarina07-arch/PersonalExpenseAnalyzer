#pragma once
#include "personal_expense/domain/Transaction.h"
#include "personal_expense/gui/ViewFilter.h"
#include <QWidget>
#include <vector>

class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;
class QStandardItemModel;
namespace personal_expense::gui
{
// Показывает вывод существующего детектора; не изменяет операции или базу.
class UnusualExpensesPage : public QWidget
{
    Q_OBJECT
public:
    explicit UnusualExpensesPage(QWidget* parent = nullptr);
    void setTransactions(const std::vector<domain::Transaction>* transactions);
    void setFilter(const ViewFilter& filter);
    ViewFilter filter() const;
signals:
    void filterChanged();
private:
    void changeMonth(int offset);
    void refresh();
    const std::vector<domain::Transaction>* transactions_ = nullptr;
    QComboBox* month_ = nullptr;
    QSpinBox* year_ = nullptr;
    QComboBox* account_ = nullptr;
    QPushButton* previous_ = nullptr;
    QPushButton* next_ = nullptr;
    QStandardItemModel* model_ = nullptr;
    QLabel* status_ = nullptr;
    QLabel* details_ = nullptr;
};
}
