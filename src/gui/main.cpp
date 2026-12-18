#include "personal_expense/gui/MainWindow.h"

#include <QApplication>
#include <QFont>

int main(int argc, char* argv[])
{
    // QApplication принимает события ОС: мышь, клавиатуру, перерисовку окна.
    QApplication app(argc, argv);
    QApplication::setOrganizationName("PersonalExpenseAnalyzer");
    QApplication::setApplicationName("PersonalExpenseAnalyzer");
    QApplication::setApplicationDisplayName("Анализатор расходов");
    QApplication::setStyle("Fusion");
    QFont font = app.font();
    font.setPointSize(10);
    app.setFont(font);

    personal_expense::gui::MainWindow window; // Конструктор MainWindow.cpp создаёт элементы окна и загружает сохранённые данные.
    window.show(); // Показывает уже созданное окно, а не создаёт новое.
    // Цикл событий работает до закрытия последнего окна.
    return app.exec(); // Ожидает события и вызывает обработчики кликов до завершения приложения.
}
