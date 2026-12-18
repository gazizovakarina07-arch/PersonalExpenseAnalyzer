#include "personal_expense/gui/CategoryDialog.h"
#include "personal_expense/application/DefaultRules.h"
#include <QComboBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>
#include <set>
#include <stdexcept>

namespace personal_expense::gui
{
CategoryDialog::CategoryDialog(const QString& description, domain::CategoryType type,
    const application::AppState& state, const std::optional<domain::Category>& current,
    CategoryDialogMode mode, QWidget* parent)
    : QDialog(parent), type_(type), creatingRule_(mode != CategoryDialogMode::SingleOperation)
{
    const bool creatingRule = creatingRule_;
    const bool editingRule = mode == CategoryDialogMode::EditRule;
    setWindowTitle(editingRule ? "Изменить правило" : creatingRule ? "Создать правило" : "Изменить категорию");
    resize(460, 240);
    auto* layout = new QVBoxLayout(this);
    layout->setSpacing(16);
    auto* descriptionLabel = new QLabel("Для описания: " + description, this);
    descriptionLabel->setTextFormat(Qt::PlainText);
    descriptionLabel->setWordWrap(true);
    layout->addWidget(descriptionLabel);
    auto* caption = new QLabel("Категория:", this);
    layout->addWidget(caption);
    choice_ = new QComboBox(this);
    choice_->setObjectName("categoryChoice");
    choice_->setEditable(true);
    choice_->setInsertPolicy(QComboBox::NoInsert);
    choice_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    choice_->setMinimumContentsLength(20);
    caption->setBuddy(choice_);
    if (!creatingRule) choice_->addItem("Без категории");
    std::set<std::string> names;
    auto add = [&](const domain::Category& c) {
        if (c.type() == type && c.name() != "Без категории") names.insert(c.name());
    };
    for (const auto& t : state.transactions) if (t.hasCategory()) add(*t.category());
    for (const auto& r : state.rules) add(r.category);
    for (const auto& b : state.budgets) add(b.category());
    for (const auto& r : application::defaultRules()) add(r.category); // DefaultRules.cpp предоставляет стандартные категории для списка выбора.
    for (const auto& name : names) choice_->addItem(QString::fromStdString(name));
    if (current && current->name() != "Без категории")
        choice_->setEditText(QString::fromStdString(current->name()));
    else if (creatingRule)
    {
        choice_->setCurrentIndex(-1);
        choice_->lineEdit()->setPlaceholderText("Выберите или введите категорию");
    }
    layout->addWidget(choice_);
    auto* hint = new QLabel(editingRule
        ? "Изменение применяется к следующим операциям. Уже назначенные категории не изменятся."
        : creatingRule
        ? "Следующие операции с таким же описанием будут относиться к этой категории. "
          "Категория текущей операции также изменится."
        : "Изменение касается только этой операции.", this);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    auto* buttons = new QDialogButtonBox(this);
    buttons->addButton("Отмена", QDialogButtonBox::RejectRole);
    buttons->addButton(creatingRule && !editingRule ? "Создать" : "Сохранить", QDialogButtonBox::AcceptRole);
    connect(buttons, &QDialogButtonBox::accepted, this, &CategoryDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

void CategoryDialog::accept()
{
    const auto name = choice_->currentText().trimmed();
    if (name.isEmpty() || (creatingRule_ && name == "Без категории"))
    {
        QMessageBox::information(this, "Выберите категорию", "Выберите или введите название категории.");
        return;
    }
    try
    {
        category_.reset();
        if (name != "Без категории") category_.emplace(name.toStdString(), type_); // Готовит выбранную категорию; назначение операции выполняет OperationEditor.cpp.
        QDialog::accept();
    }
    catch (const std::exception& e)
    {
        QMessageBox::warning(this, "Не удалось выбрать категорию", QString::fromUtf8(e.what()));
    }
}
}
