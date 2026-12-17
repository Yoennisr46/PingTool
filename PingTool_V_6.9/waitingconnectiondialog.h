// waitingconnectiondialog.h
#ifndef WAITINGCONNECTIONDIALOG_H
#define WAITINGCONNECTIONDIALOG_H

#include <QDialog>
#include "databasehelper.h"

class QLabel;
class QPushButton;
class QTimer;

// Diálogo modal que aparece al arrancar la aplicación cuando la base
// de datos configurada no responde.
//
// Opciones para el usuario:
//   • Esperar conexión (polling cada 3 s, se cierra en cuanto conecta)
//   • Usar SQLite local (guarda backup de la config remota y cambia a local)
//   • Cancelar (cierra la aplicación)
//
// Uso típico (main.cpp):
//     WaitingConnectionDialog dlg;
//     dlg.exec();
//     switch (dlg.result()) {
//     case WaitingConnectionDialog::Connected:      /* continuar */ break;
//     case WaitingConnectionDialog::SwitchedToLocal:/* continuar */ break;
//     case WaitingConnectionDialog::Cancelled:      return 0;
//     }
class WaitingConnectionDialog : public QDialog
{
    Q_OBJECT
public:
    enum Result {
        Connected,        // la BD remota volvió a responder
        SwitchedToLocal,  // el usuario cambió a SQLite local
        Cancelled         // el usuario canceló
    };

    explicit WaitingConnectionDialog(QWidget *parent = nullptr);

    Result result() const { return m_result; }

private slots:
    void tick();
    void onSwitchToLocal();

private:
    DatabaseHelper  m_helper;
    QLabel         *m_titleLabel     = nullptr;
    QLabel         *m_targetLabel    = nullptr;
    QLabel         *m_statusLabel    = nullptr;
    QLabel         *m_backupNoteLabel = nullptr;
    QPushButton    *m_btnLocal       = nullptr;
    QPushButton    *m_btnCancel      = nullptr;
    QTimer         *m_timer          = nullptr;

    int    m_attempts = 0;
    Result m_result   = Cancelled;
};

#endif // WAITINGCONNECTIONDIALOG_H