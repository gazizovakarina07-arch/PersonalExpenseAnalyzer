#include "personal_expense/gui/BudgetDialog.h"
#include "personal_expense/application/BudgetEditor.h"
#include "personal_expense/application/DefaultRules.h"
#include "personal_expense/presentation/MoneyFormatter.h"
#include <QComboBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QVBoxLayout>
#include <algorithm>
#include <exception>
#include <set>
#include <stdexcept>

namespace personal_expense::gui
{
BudgetDialog::BudgetDialog(const application::AppState& state, int year, int month,
    const domain::Budget* existing, QWidget* parent)
    : QDialog(parent), state_(state), year_(year), month_(month), editing_(existing != nullptr)
{
    const domain::Date period(year, month, 1);
    setWindowTitle(existing ? "Изменить бюджет" : "Добавить бюджет");
    resize(460, 300);
    auto* layout = new QVBoxLayout(this);
    layout->setSpacing(12);
    layout->addWidget(new QLabel("Месяц: " + QString::fromStdString(period.toIsoString().substr(0,7)), this));
    auto* caption = new QLabel("Категория расходов:", this);
    layout->addWidget(caption);
    category_ = new QComboBox(this);
    category_->setObjectName("budgetCategory");
    category_->setEditable(!editing_);
    category_->setInsertPolicy(QComboBox::NoInsert);
    category_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    category_->setMinimumContentsLength(20);
    caption->setBuddy(category_);
    if (existing)
    {
        category_->addItem(QString::fromStdString(existing->category().name()));
        category_->setEnabled(false); // Редактируем лимит, не переименовываем категорию.
    }
    else
    {
        std::set<std::string> names;
        auto add = [&](const domain::Category& c) {
            if (c.type() == domain::CategoryType::Expense && c.name() != "Без категории") names.insert(c.name());
        };
        for (const auto& t : state.transactions) if (t.hasCategory()) add(*t.category());
        for (const auto& r : state.rules) add(r.category);
        for (const auto& b : state.budgets) add(b.category());
        for (const auto& r : application::defaultRules()) add(r.category);
        for (const auto& name : names) category_->addItem(QString::fromStdString(name));
        category_->setCurrentIndex(-1);
        category_->lineEdit()->setPlaceholderText("Выберите или введите категорию");
    }
    layout->addWidget(category_);
    auto* limitCaption = new QLabel("Лимит в рублях:", this);
    layout->addWidget(limitCaption);
    limit_ = new QLineEdit(this);
    limit_->setObjectName("budgetLimit");
    limit_->setPlaceholderText("Например, 10000 или 10000,50");
    limitCaption->setBuddy(limit_);
    if (existing)
    {
        auto text = QString::fromStdString(presentation::formatMoney(existing->limitCents()));
        text.remove(' ');
        limit_->setText(text);
    }
    layout->addWidget(limit_);
    auto* hint = new QLabel("Лимит учитывает расходы этой категории по всем счетам. "
        "Можно запланировать бюджет до появления покупок.", this);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    error_ = new QLabel(this);
    error_->setObjectName("budgetDialogError");
    error_->setTextFormat(Qt::PlainText);
    error_->setWordWrap(true);
    error_->setStyleSheet("color: #b42318;");
    error_->hide();
    layout->addWidget(error_);
    auto* buttons = new QDialogButtonBox(this);
    buttons->addButton("Отмена", QDialogButtonBox::RejectRole);
    buttons->addButton("Сохранить", QDialogButtonBox::AcceptRole);
    connect(buttons, &QDialogButtonBox::accepted, this, &BudgetDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

void BudgetDialog::accept()
{
    try
    {
        // Существующее имя сохраняем точно; новый ввод очищаем от случайных краевых пробелов.
        const auto name = editing_ ? category_->currentText() : category_->currentText().trimmed();
        if (name.isEmpty() || name == "Без категории")
            throw std::invalid_argument("Выберите или введите именованную категорию расходов");
        if (!editing_ && std::any_of(state_.budgets.begin(), state_.budgets.end(), [&](const auto& current) {
            return current.year() == year_ && current.month() == month_ && current.category().name() == name.toStdString();
        }))
            throw std::invalid_argument("Бюджет этой категории уже есть. Выберите его в таблице и нажмите «Изменить лимит».");
        const auto limit = application::BudgetEditor::parseLimit(limit_->text().trimmed().toStdString()); // BudgetEditor.cpp превращает введённые рубли в копейки и проверяет лимит.
        budget_.emplace(domain::Category(name.toStdString(), domain::CategoryType::Expense), year_, month_, limit); // Создаёт проверенный Budget; сохраняет его позже обработчик MainWindow.cpp.
        QDialog::accept();
    }
    catch (const std::exception& e)
    {
        budget_.reset();
        error_->setText(QString::fromUtf8(e.what()));
        error_->show();
    }
}
}
