// settingswindow.h
#ifndef SETTINGSWINDOW_H
#define SETTINGSWINDOW_H

#include <QDialog>
#include <QSqlDatabase>
#include <QSqlTableModel>
#include <QHash>
#include "dbconfig.h"
#include "databasehelper.h"

class QTabWidget;
class QTableView;
class QLineEdit;
class QComboBox;
class QSpinBox;
class QLabel;
class QPushButton;
class QCheckBox;

class IpOrderedModel : public QSqlTableModel {
    Q_OBJECT
public:
    using QSqlTableModel::QSqlTableModel;
protected:
    QString selectStatement() const override;
};

class SettingsWindow : public QDialog {
    Q_OBJECT
public:
    explicit SettingsWindow(QSqlDatabase db, const QString &loggedUser,
                            QWidget *parent = nullptr);
    ~SettingsWindow();

signals:
    void settingsChanged();

protected:
    void done(int r) override;

private slots:
    // Equipos
    void onAddEquipo();
    void onDeleteEquipo();
    void onSaveEquipos();
    void onRevertEquipos();
    // Usuarios
    void onAddUser();
    void onDeleteUser();
    void onChangePassword();
    void onSaveUsers();
    void onRevertUsers();
    // Historial
    void onPurgeHistory();
    void onDeleteHistRows();
    void onRefreshHistory();
    // General
    void onBrowseAlarm();
    void onSaveGeneral();
    void onThemeChanged();

    // Mantenimiento
    void onResetMonitorCount();
    void onResetDatabase();

    // Respaldo
    void onSaveBackup();
    void onBackupNow();
    void onBackupFreqChanged(int index);
    void onBackupBrowseDir();
    void refreshBackupStatus();

    // [NEW] Respaldo: rutas manuales de las herramientas de volcado
    void onBrowseMysqldump();
    void onBrowsePgdump();
    void onTestDumpTools();

    // Servicio del sistema
    void onSvcInstall();
    void onSvcUninstall();
    void onSvcStart();
    void onSvcStop();
    void refreshServiceStatus();

    void onDbModeChanged(int index);
    void onDbDriverChanged(int index);
    void onTestDbConnection();

private:
    QSqlDatabase db;
    QString loggedUser;

    IpOrderedModel *modelEquipos = nullptr;
    QSqlTableModel *modelUsers   = nullptr;
    QSqlTableModel *modelHist    = nullptr;

    QTableView *tvEquipos = nullptr;
    QTableView *tvUsers   = nullptr;
    QTableView *tvHist    = nullptr;

    QLineEdit *alarmFileEdit    = nullptr;
    QComboBox *themeModeCombo   = nullptr;
#ifdef Q_OS_WIN
    QComboBox *preferredTerminalCombo = nullptr;
#endif

    QHash<QString, QSpinBox*> m_timerSpins;

    QComboBox *dbModeCombo     = nullptr;
    QComboBox *dbDriverCombo   = nullptr;
    QLineEdit *dbHostEdit      = nullptr;
    QSpinBox  *dbPortSpin      = nullptr;
    QLineEdit *dbNameEdit      = nullptr;
    QLineEdit *dbUserEdit      = nullptr;
    QLineEdit *dbPasswordEdit  = nullptr;

    QLabel      *m_svcStatusLabel  = nullptr;
    QLabel      *m_svcDetailLabel  = nullptr;
    QPushButton *m_svcBtnInstall   = nullptr;
    QPushButton *m_svcBtnUninstall = nullptr;
    QPushButton *m_svcBtnStart     = nullptr;
    QPushButton *m_svcBtnStop      = nullptr;
    QPushButton *m_svcBtnRefresh   = nullptr;

    // Widgets de la pestaña "Respaldo"
    QCheckBox   *m_backupEnabledCheck    = nullptr;
    QComboBox   *m_backupFreqCombo       = nullptr;
    QSpinBox    *m_backupHourSpin        = nullptr;
    QComboBox   *m_backupDayOfWeekCombo  = nullptr;
    QSpinBox    *m_backupDayOfMonthSpin  = nullptr;
    QLineEdit   *m_backupDirEdit         = nullptr;
    QSpinBox    *m_backupMaxKeepSpin     = nullptr;
    QCheckBox   *m_backupCompressCheck   = nullptr;
    QLabel      *m_backupStatusLabel     = nullptr;
    QPushButton *m_backupNowBtn          = nullptr;
    QLabel      *m_backupLastRunLabel    = nullptr;
    QLabel      *m_backupDayOfWeekLabel  = nullptr;
    QLabel      *m_backupDayOfMonthLabel = nullptr;

    // [NEW] Rutas manuales de las herramientas de volcado
    QLineEdit   *m_mysqldumpPathEdit     = nullptr;
    QLineEdit   *m_pgdumpPathEdit        = nullptr;

    void buildEquiposTab(QTabWidget *tabs);
    void buildUsersTab(QTabWidget *tabs);
    void buildHistoryTab(QTabWidget *tabs);
    void buildGeneralTab(QTabWidget *tabs);
    void buildBackupTab(QTabWidget *tabs);
    void buildServiceTab(QTabWidget *tabs);

    void runElevatedService(const QStringList &args);

    int passwordColumnIndex() const;
};
#endif // SETTINGSWINDOW_H