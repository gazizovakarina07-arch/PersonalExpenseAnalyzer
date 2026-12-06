#pragma once
#include "personal_expense/application/AppState.h"
#include <QWidget>

class QLabel;
class QComboBox;
class QSpinBox;
class QPushButton;
class QTableWidget;
namespace personal_expense::gui
{
class BudgetsPage : public QWidget
{
    Q_OBJECT
public:
    explicit BudgetsPage(QWidget* parent = nullptr);
    void setState(const application::AppState* state);
    void setPeriod(int year, int month);
    int year() const;
    int month() const;
signals:
    void periodChanged();
    void addRequested();
    void editRequested(qulonglong sourceIndex);
    void removeRequested(qulonglong sourceIndex);
private:
    void changeMonth(int offset);
    void refresh();
    const application::AppState* state_ = nullptr;
    QComboBox* month_ = nullptr;
    QSpinBox* year_ = nullptr;
    QPushButton* previous_ = nullptr;
    QPushButton* next_ = nullptr;
    QPushButton* edit_ = nullptr;
    QPushButton* remove_ = nullptr;
    QTableWidget* table_ = nullptr;
    QLabel* status_ = nullptr;
};
}
