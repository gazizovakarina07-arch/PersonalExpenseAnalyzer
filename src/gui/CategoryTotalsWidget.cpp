#include "personal_expense/gui/CategoryTotalsWidget.h"
#include "personal_expense/presentation/MoneyFormatter.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QProgressBar>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace personal_expense::gui
{
CategoryTotalsWidget::CategoryTotalsWidget(domain::CategoryType type, QWidget* parent)
    : QWidget(parent), type_(type)
{
    if (type_ != domain::CategoryType::Income && type_ != domain::CategoryType::Expense)
        throw std::invalid_argument("Неизвестный тип категорий отчёта");
    const bool income = type_ == domain::CategoryType::Income;
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);
    auto* title = new QLabel(income ? "Доходы по категориям" : "Расходы по категориям", this);
    title->setObjectName("categoriesTitle");
    layout->addWidget(title);
    emptyMessage_ = new QLabel(income ? "В выбранном периоде доходов нет."
        : "В выбранном периоде расходов нет.", this);
    emptyMessage_->setWordWrap(true);
    layout->addWidget(emptyMessage_);
    rows_ = new QVBoxLayout;
    rows_->setSpacing(12);
    layout->addLayout(rows_);

    setStyleSheet(R"(
        QLabel#categoriesTitle { font-size: 18px; font-weight: 600; }
        QFrame#categoryRow { background-color: white; border: 1px solid #e1e7f0; border-radius: 8px; }
        QFrame#categoryRow QLabel { background-color: transparent; border: none; }
        QLabel#categoryAmount { font-weight: 600; }
        QProgressBar { background-color: #e6eeff; border: none; border-radius: 4px; }
        QProgressBar::chunk { background-color: #2563eb; border-radius: 4px; }
    )");
    if (income)
        setStyleSheet(styleSheet() + R"(
            QProgressBar { background-color: #dcf4e7; }
            QProgressBar::chunk { background-color: #16834b; }
        )");
    clear();
}

void CategoryTotalsWidget::clear()
{
    // Удаляем прежние строки, чтобы фильтры не оставляли старые категории на экране.
    while (auto* item = rows_->takeAt(0))
    {
        delete item->widget();
        delete item;
    }
    hide();
}

void CategoryTotalsWidget::showReport(const application::Report& report)
{
    clear();
    // У каждого блока свои итоги и знаменатель: доходы не смешиваются с расходами.
    const bool income = type_ == domain::CategoryType::Income;
    const auto& totals = income ? report.incomeCategories : report.expenseCategories; // Берёт группу из готового Report, а не пересчитывает операции.
    const auto totalCents = income ? report.income : report.expenses;
    struct Row
    {
        QString name;
        std::int64_t cents;
    };
    std::vector<Row> categories;
    for (const auto& entry : totals.named)
    {
        auto name = QString::fromStdString(entry.first);
        // Настоящее имя категории не смешиваем с отсутствием категории.
        if (name == "Без категории") name += " (название категории)";
        categories.push_back({name, entry.second});
    }
    if (totals.uncategorizedCount != 0)
        categories.push_back({"Без категории", totals.uncategorized});

    std::sort(categories.begin(), categories.end(), [](const Row& a, const Row& b) {
        if (a.cents != b.cents) return a.cents > b.cents; // Большие суммы идут первыми; «Без категории» сортируется на общих основаниях.
        return a.name < b.name;
    });
    emptyMessage_->setVisible(totalCents == 0);
    const QLocale russian(QLocale::Russian, QLocale::Russia);
    if (totalCents > 0)
    {
        for (const auto& category : categories)
        {
            // Дробная арифметика только для длины полосы и процентов, не для денег.
            // Приведение до умножения исключает переполнение int64_t.
            const long double share = static_cast<long double>(category.cents) / totalCents; // Доля нужна для процента и полосы; денежные итоги остаются целыми копейками.
            const double percent = static_cast<double>(share * 100);
            const QString percentText = (percent > 0 && percent < 0.1)
                ? QString("<0,1 %") : russian.toString(percent, 'f', 1) + " %";
            const QString amount = QString::fromStdString(presentation::formatMoney(category.cents)) + " ₽";

            auto* row = new QFrame(this);
            row->setObjectName("categoryRow");
            auto* rowLayout = new QVBoxLayout(row);
            rowLayout->setContentsMargins(14, 12, 14, 12);
            rowLayout->setSpacing(8);
            auto* name = new QLabel(category.name, row);
            name->setTextFormat(Qt::PlainText);
            name->setWordWrap(true);
            rowLayout->addWidget(name);
            auto* figures = new QHBoxLayout;
            auto* amountLabel = new QLabel(amount, row); // Создаёт видимую надпись с уже отформатированной суммой категории.
            amountLabel->setObjectName("categoryAmount");
            amountLabel->setWordWrap(true);
            figures->addWidget(amountLabel, 1);
            figures->addWidget(new QLabel(percentText, row));
            rowLayout->addLayout(figures);
            auto* bar = new QProgressBar(row);
            bar->setRange(0, 10000);
            bar->setValue(std::clamp(static_cast<int>(std::lround(share * 10000)), 0, 10000));
            bar->setTextVisible(false);
            bar->setFixedHeight(10);
            bar->setAccessibleName(category.name + ": " + amount + ", " + percentText);
            bar->setToolTip(category.name + ": " + amount + " (" + percentText + ")");
            rowLayout->addWidget(bar);
            rows_->addWidget(row);
        }
    }
    show();
}
}
