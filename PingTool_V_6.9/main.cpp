// main.cpp
#include "loginwindow.h"
#include "thememanager.h"
#include "databasehelper.h"
#include "iconprovider.h"
#include "waitingconnectiondialog.h"             // [NEW]

#include <QApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QSqlDatabase>
#include <QSqlQuery>

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);

    QCoreApplication::setOrganizationName(QStringLiteral("PingTool"));
    QCoreApplication::setApplicationName(QStringLiteral("PingTool"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1"));

    QGuiApplication::setDesktopFileName(QStringLiteral("PingTool"));
    app.setWindowIcon(Icons::appIcon());
    Icons::printMissingResources();

    // ============================================================
    // [NEW] Verificar disponibilidad de la BD ANTES de mostrar login.
    // Si no responde, ofrecer al usuario:
    //   - Esperar la conexión (polling cada 3 s)
    //   - Usar SQLite local (guarda backup y cambia config)
    //   - Cancelar (salir)
    // ============================================================
    {
        DatabaseHelper helper;
        QSqlDatabase db = helper.getDatabase();
        bool ok = false;
        if (db.isOpen()) {
            QSqlQuery probe(db);
            ok = probe.exec("SELECT 1") && probe.next();
        } else {
            ok = db.open();
        }

        if (!ok) {
            WaitingConnectionDialog dlg;
            dlg.exec();
            switch (dlg.result()) {
            case WaitingConnectionDialog::Connected:
            case WaitingConnectionDialog::SwitchedToLocal:
                // Continuar con LoginWindow (usará la nueva config si cambió).
                break;
            case WaitingConnectionDialog::Cancelled:
            default:
                return 0;    // usuario canceló → salir
            }
        }
    }

    // Aplicar tema guardado (o fallback si BD aún no responde).
    {
        DatabaseHelper helper;
        QSqlDatabase db = helper.getDatabase();
        if (db.isOpen())
            Theme::applyFromSettings(app, db);
        else
            Theme::apply(app, Theme::System);
    }

    auto *login = new LoginWindow();
    login->setAttribute(Qt::WA_DeleteOnClose);
    login->show();

    if (auto *screen = QGuiApplication::primaryScreen()) {
        const QRect geo = screen->availableGeometry();
        login->move(geo.center() - login->frameGeometry().center() + login->pos());
    }
    return app.exec();
}