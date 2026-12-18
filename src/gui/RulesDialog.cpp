#include "personal_expense/gui/RulesDialog.h"
#include "personal_expense/gui/CategoryDialog.h"
#include "personal_expense/application/DefaultRules.h"
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>
#include <exception>
#include <utility>

namespace personal_expense::gui
{
namespace
{
void showFailure(QWidget* parent, const std::exception& e)
{
    QMessageBox message(QMessageBox::Warning, "Не удалось сохранить",
        "Изменение не сохранено. Прежние данные оставлены без изменений.", QMessageBox::Ok, parent);
    message.setDetailedText(QString::fromUtf8(e.what()));
    message.exec();
}
}

RulesDialog::RulesDialog(const application::AppState& state, Change change, Remove remove,
    QWidget* parent) : QDialog(parent), state_(state), change_(std::move(change)), remove_(std::move(remove))
{
    setWindowTitle("Управление правилами");
    resize(620, 420);
    auto* layout = new QVBoxLayout(this);
    auto* hint = new QLabel("Ваши правила. Изменение или удаление правила не меняет уже назначенные категории.", this);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    list_ = new QListWidget(this);
    list_->setObjectName("userRulesList");
    list_->setWordWrap(true);
    layout->addWidget(list_, 1);
    auto* actions = new QHBoxLayout;
    edit_ = new QPushButton("Изменить категорию", this);
    removeButton_ = new QPushButton("Удалить", this);
    actions->addWidget(edit_);
    actions->addWidget(removeButton_);
    layout->addLayout(actions);
    auto* close = new QDialogButtonBox(this);
    close->addButton("Закрыть", QDialogButtonBox::RejectRole);
    layout->addWidget(close);
    connect(close, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(edit_, &QPushButton::clicked, this, &RulesDialog::edit);
    connect(removeButton_, &QPushButton::clicked, this, &RulesDialog::remove);
    connect(list_, &QListWidget::currentRowChanged, this, [this](int) {
        const auto* item = list_->currentItem();
        const bool selected = item && item->data(Qt::UserRole).isValid();
        edit_->setEnabled(selected);
        removeButton_->setEnabled(selected);
    });
    refresh();
}

void RulesDialog::refresh()
{
    list_->clear();
    edit_->setEnabled(false);
    removeButton_->setEnabled(false);
    for (std::size_t i = 0; i < state_.rules.size(); ++i)
    {
        const auto& rule = state_.rules[i];
        if (application::reusableUserRules({rule}).empty()) continue;
        const auto condition = rule.kind == application::RuleKind::ExactDescription
            ? QString("Описание: ") : QString("Описание содержит: ");
        const auto type = rule.category.type() == domain::CategoryType::Income ? "Доход" : "Расход";
        auto* item = new QListWidgetItem(condition + QString::fromStdString(rule.text)
            + "\n" + type + " → " + QString::fromStdString(rule.category.name()), list_);
        item->setData(Qt::UserRole, QVariant::fromValue(static_cast<qulonglong>(i)));
    }
    if (list_->count() == 0)
    {
        auto* empty = new QListWidgetItem("Вы ещё не создали правил. Создайте правило из категории операции.", list_);
        empty->setFlags(Qt::NoItemFlags);
    }
}

void RulesDialog::edit()
{
    const auto* item = list_->currentItem();
    if (!item || !item->data(Qt::UserRole).isValid()) return;
    const auto index = static_cast<std::size_t>(item->data(Qt::UserRole).toULongLong());
    const auto& rule = state_.rules.at(index);
    CategoryDialog dialog(QString::fromStdString(rule.text), rule.category.type(), state_, rule.category,
        CategoryDialogMode::EditRule, this);
    if (dialog.exec() != QDialog::Accepted) return;
    try { change_(index, *dialog.selectedCategory()); refresh(); } // Вызывает обработчик, переданный MainWindow.cpp: он сохраняет правило через OperationEditor.
    catch (const std::exception& e) { showFailure(this, e); }
}

void RulesDialog::remove()
{
    const auto* item = list_->currentItem();
    if (!item || !item->data(Qt::UserRole).isValid()) return;
    const auto index = static_cast<std::size_t>(item->data(Qt::UserRole).toULongLong());
    QMessageBox confirm(QMessageBox::Question, "Удалить правило?",
        "Следующие операции больше не будут определяться этим правилом. "
        "Категории сохранённых операций останутся прежними.", QMessageBox::NoButton, this);
    auto* yes = confirm.addButton("Удалить", QMessageBox::AcceptRole);
    auto* cancel = confirm.addButton("Отмена", QMessageBox::RejectRole);
    confirm.setDefaultButton(cancel);
    confirm.exec();
    if (confirm.clickedButton() != yes) return;
    try { remove_(index); refresh(); } // Переданный обработчик удаляет правило и сохраняет состояние; затем обновляется список окна.
    catch (const std::exception& e) { showFailure(this, e); }
}
}
