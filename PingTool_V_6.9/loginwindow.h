// loginwindow.h
#ifndef LOGINWINDOW_H
#define LOGINWINDOW_H

#include <QDialog>
#include "databasehelper.h"

class QLabel;
class QLineEdit;
class QPushButton;

// Diálogo de login de PingTool.
//
// Reescrito sin .ui para:
//   - Eliminar el código generado por Qt Designer (basura).
//   - Centralizar el layout en código (más fácil de mantener y traducir).
//   - Heredar de QDialog en vez de QMainWindow (no se necesita menú ni
//     statusbar).
class LoginWindow : public QDialog
{
    Q_OBJECT

public:
    explicit LoginWindow(QWidget *parent = nullptr);
    ~LoginWindow() override;

private slots:
    void onLoginClicked();

private:
    DatabaseHelper m_dbHelper;
    int m_failedAttempts = 0;

    QLabel      *m_iconLabel    = nullptr;
    QLabel      *m_welcomeLabel = nullptr;
    QLineEdit   *m_usernameEdit = nullptr;
    QLineEdit   *m_passwordEdit = nullptr;
    QPushButton *m_loginBtn     = nullptr;
};

#endif // LOGINWINDOW_H