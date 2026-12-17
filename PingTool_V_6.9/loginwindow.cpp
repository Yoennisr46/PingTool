// loginwindow.cpp
#include "loginwindow.h"
#include "mainwindow.h"
#include "centeredmessagebox.h"
#include "iconprovider.h"

#include <QVBoxLayout>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QShortcut>
#include <QCryptographicHash>
#include <QApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QIcon>
#include <QKeySequence>

LoginWindow::LoginWindow(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("PingTool — Iniciar sesión"));
    setWindowIcon(Icons::appIcon());
    setWindowFlags(windowFlags()
                   & ~Qt::WindowContextHelpButtonHint
                   & ~Qt::WindowMaximizeButtonHint);
    setFixedSize(320, 400);

    auto *mainLay = new QVBoxLayout(this);
    mainLay->setContentsMargins(28, 24, 28, 20);
    mainLay->setSpacing(14);

    // ---------- Icono superior ----------
    m_iconLabel = new QLabel(this);
    m_iconLabel->setAlignment(Qt::AlignCenter);
    m_iconLabel->setPixmap(Icons::get(Icons::Network).pixmap(80, 80));
    mainLay->addWidget(m_iconLabel);

    // ---------- Mensaje de bienvenida ----------
    m_welcomeLabel = new QLabel(
        tr("Bienvenido a <b>PingTool</b>.<br>"
           "Por favor, autentíquese."), this);
    m_welcomeLabel->setAlignment(Qt::AlignCenter);
    m_welcomeLabel->setWordWrap(true);
    m_welcomeLabel->setTextFormat(Qt::RichText);
    mainLay->addWidget(m_welcomeLabel);

    // ---------- Formulario ----------
    auto *formLay = new QFormLayout();
    formLay->setSpacing(10);
    formLay->setLabelAlignment(Qt::AlignLeft);
    formLay->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);

    m_usernameEdit = new QLineEdit(this);
    m_usernameEdit->setPlaceholderText(tr("nombre de usuario"));
    m_usernameEdit->setClearButtonEnabled(true);
    m_usernameEdit->setMinimumHeight(30);

    m_passwordEdit = new QLineEdit(this);
    m_passwordEdit->setPlaceholderText(tr("contraseña"));
    m_passwordEdit->setEchoMode(QLineEdit::Password);
    m_passwordEdit->setMinimumHeight(30);

    formLay->addRow(tr("Usuario:"),    m_usernameEdit);
    formLay->addRow(tr("Contraseña:"), m_passwordEdit);

    mainLay->addLayout(formLay);
    mainLay->addStretch(1);

    // ---------- Botón de acceso ----------
    // El QPushButton tiene fondo azul (#3498db en claro, #0e639c en
    // oscuro) con texto blanco. El icono debe ser blanco SIEMPRE para
    // contrastar sobre ese azul, independientemente del tema.
    m_loginBtn = new QPushButton(tr("Acceder"), this);
    m_loginBtn->setIcon(Icons::get(Icons::Login, QColor("#ffffff")));
    m_loginBtn->setIconSize(QSize(18, 18));
    m_loginBtn->setDefault(true);
    m_loginBtn->setMinimumHeight(36);
    mainLay->addWidget(m_loginBtn);

    connect(m_loginBtn, &QPushButton::clicked,
            this, &LoginWindow::onLoginClicked);

    // ---------- Atajos ----------
    auto *scReturn = new QShortcut(QKeySequence(Qt::Key_Return), this);
    auto *scEnter  = new QShortcut(QKeySequence(Qt::Key_Enter),  this);
    connect(scReturn, &QShortcut::activated,
            this, &LoginWindow::onLoginClicked);
    connect(scEnter,  &QShortcut::activated,
            this, &LoginWindow::onLoginClicked);

    auto *scEsc = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    connect(scEsc, &QShortcut::activated,
            qApp, &QApplication::quit);

    // ---------- Centrar en pantalla ----------
    if (auto *screen = QGuiApplication::primaryScreen()) {
        const QRect sg = screen->availableGeometry();
        move(sg.center() - frameGeometry().center() + pos());
    }

    m_usernameEdit->setFocus();
}

LoginWindow::~LoginWindow() = default;

void LoginWindow::onLoginClicked()
{
    const QString username = m_usernameEdit->text().trimmed();
    const QString password = m_passwordEdit->text();

    if (username.isEmpty() || password.isEmpty()) {
        CenteredMessageBox::warning(this, tr("Campos vacíos"),
                                    tr("Por favor, ingrese usuario y contraseña."));
        return;
    }

    const QByteArray hash =
        QCryptographicHash::hash(password.toUtf8(), QCryptographicHash::Sha256);

    if (m_dbHelper.validateUser(username, hash)) {
        auto *mainWindow = new MainWindow();
        mainWindow->setAttribute(Qt::WA_DeleteOnClose);
        mainWindow->show();
        mainWindow->setLoggedUser(username);
        close();
        return;
    }

    ++m_failedAttempts;
    const int remaining = 3 - m_failedAttempts;

    if (m_failedAttempts >= 3) {
        CenteredMessageBox::critical(this, tr("Login fallido"),
                                     tr("Ha alcanzado el número máximo de intentos "
                                        "fallidos.\nLa aplicación se cerrará."));
        QApplication::exit(0);
        return;
    }

    CenteredMessageBox::warning(this, tr("Login inválido"),
                                tr("Credenciales incorrectas.\n"
                                   "Intentos restantes: %1").arg(remaining));
    m_passwordEdit->clear();
    m_passwordEdit->setFocus();
}

// === FIN DEL ARCHIVO ===