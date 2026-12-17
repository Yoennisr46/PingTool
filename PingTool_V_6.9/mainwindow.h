// mainwindow.h
#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QtGlobal>
#include <QMainWindow>
#include <QSqlTableModel>
#include <QSqlDatabase>
#include <QProgressBar>
#include <QLabel>
#include <QProcess>
#include <QTimer>
#include <QCloseEvent>
#include <QMediaPlayer>
#include <QMovie>
#include <QFutureWatcher>
#include <QSharedPointer>
#include <QStandardItemModel>
#include <QSet>
#include "pingthread.h"
#include "databasehelper.h"
#include "checkablesqlmodel.h"
#include "settingswindow.h"
#include "leaderelection.h"
#include "backupmanager.h"
#ifdef Q_OS_WIN
#include "taskbarprogresshelper.h"
#endif

class QAudioOutput;
class QPushButton;
class LedDisplayLabel;
class ConnectionMonitor;

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

struct PingResult { QString ip; bool alive; };

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    void setLoggedUser(const QString &username);
    ~MainWindow();

private slots:
    void on_action_Iniciar_triggered();
    void on_action_Detener_triggered();
    void updateProgress(int value);
    void updateStatus(const QString &message);
    void totalCount(int value);
    void updatePingRestartCounter();
    void showTableContextMenu(const QPoint &pos);
    void sonarAlarma();
    void on_action_Salir_triggered();
    void on_Salirbtn_clicked();
    void on_restartPing_clicked();
    void on_stopPing_clicked();
    void on_searchBtn_clicked();
    void on_searchText_returnPressed();
    void on_atrasBtn_clicked();
    void on_action_About_triggered();
    void on_toolbtn_clicked();
    void closeEvent(QCloseEvent *event);
    void on_actionactualizarDB_triggered();
    void on_tableView_doubleClicked(const QModelIndex &index);
    void on_saveFileListBtn_clicked();
    void forceActVista();
    void cleanAlarmSate();
    void actualizarDB();
    void on_MuteAlarmbtn_clicked();
    void on_unMuteAlarmbtn_clicked();
    void on_actionDescubrir_rango_IP_triggered();
    void on_ipFinLineEdit_returnPressed();
    void on_ipInicioLineEdit_returnPressed();
    void on_showHistoryLog();
    void on_constPingStart();
    void on_tracePath();
    void initializeHistory();
    void configModelo();
    void selectModelos();
    void selectModeloHist();
    void on_actionConfiguraci_n_triggered();
    void on_actionMostrarHist_triggered();
    void on_actionEliminarHist_triggered();
    void on_MuteAlarmSelectedbtn_clicked();
    QList<int> getSelectedAlarmIds();
    void silenciarAlarmasSeleccionadas();
    void activarAlarmasSeleccionadas();
    void on_unMuteAlarmSelectedbtn_clicked();
    void on_scanBtn_clicked();
    void on_insertBtn_clicked();
    void on_insertFromTableBtn_clicked();
    void on_connectTelnet();
    void on_connectSsh();
    void on_connectWeb();
    void on_openSettings();
    void setupLoadingAnimation();
    void setupLoadingAnimationOff();
    void onLeadershipChanged(bool isLeader);
    void on_actionChangeUser_triggered();
    void on_actionShowNetworkMap_triggered();
    void on_actionHelp_triggered();
    void selectAllEquipos();
    void deselectAllEquipos();
    void selectEquiposWithActiveAlarm();
    void selectEquiposWithMutedAlarm();
    void showEquiposHeaderContextMenu(const QPoint &pos);
    void selectAllScan();
    void selectScanAllOnline();
    void selectScanAllNew();
    void selectScanAllNewOnline();
    void deselectAllScan();
    void showScanTableContextMenu(const QPoint &pos);
    void onMapDeviceAction(int deviceId, const QString &action);
    void onRefreshCurrentView();
    void refreshMonitorCountLabel();
    void onTableClicked(const QModelIndex &index);

    // Slots de ConnectionMonitor
    void onConnectionLost(const QString &reason);
    void onConnectionRestored(qint64 outageMs);
    void onStillDisconnected(int consecutiveFailures, qint64 outageMs);

private:
    PingThread *m_pingThread;
    CheckableSqlModel *model;
    QSqlTableModel *modelHistory;
    QSqlTableModel *modelHistoryDevice;
    QTimer *countdownTimer;
    QTimer *alarmTimer;
    QTimer *actVistaTimer;
    QTimer *retardoActualizaDBTimer;
    QProgressBar *statusBarProgressBar;
    QProgressBar *statusBarProgressBarScan;
    QLabel *totalOfflineIp;
    QLabel *loggedUserLabel;
    QLabel *cantMonLabel;
    QLabel *pingRestartCounterLabel;

    LedDisplayLabel *m_leaderDisplay = nullptr;

    ConnectionMonitor *m_connMonitor     = nullptr;
    QLabel            *m_connectionBanner = nullptr;

    bool m_isRunning = false;
    Ui::MainWindow *ui;
    DatabaseHelper m_databaseHelper;
    QSqlDatabase db = m_databaseHelper.getDatabase();
    QString loggedUser;
    QString loggedFullName;
    int privilegeLevel = 0;
    int secondsRemaining = 0;
    bool cerrrarApp = false;
    bool actualizaVista = true;
    bool m_firstCyclePending = true;
    bool muteAllAlarm = false;

    QString m_lastHistoryIp;

    QMediaPlayer *playerAlarm = nullptr;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    QAudioOutput *alarmOutput = nullptr;
#endif

    QProcess *processPing = nullptr;
    QProcess *processTracePath = nullptr;
    QMovie *movieOff = nullptr;
    QMovie *movieOn = nullptr;
    void updateAlarmButtonsVisibility();
    void refreshIcons();

    LeaderElection *m_leaderElection = nullptr;
    BackupManager  *m_backupManager  = nullptr;

    bool m_changingUser = false;

    QFutureWatcher<PingResult> *m_scanWatcher = nullptr;
    QStandardItemModel         *m_scanModel   = nullptr;
    QTimer                     *m_scanFlushTimer = nullptr;
    QSharedPointer<int>         m_scanProcessedCount;
    bool                        m_scanInProgress = false;
    int                         m_scanTotal      = 0;

    void configureScanTableHeader();
    QStringList generateIpRange(const QString &startIp, const QString &endIp);
    void launchSshConnection(const QString &ip, const QString &user);
    void launchTelnetConnection(const QString &ip);
    bool launchDetached(const QString &program, const QStringList &args,
                        const QString &dialogTitle, QString *errMsg = nullptr);
    void selectDeviceById(int deviceId);
    void muteAlarmForDevice(int id);
    void unmuteAlarmForDevice(int id);
    void setDeviceManaged(int id, bool managed);
    void setupLeaderDisplay();
    void refreshLeaderDisplay();
    void stopMonitoring(bool releaseLeadership);

    // ============================================================
    // [NEW] Re-aplica la configuración de columnas del tableView
    // principal (headers por nombre, columnas ocultas, resize modes).
    //
    // Se llama desde configModelo() y desde cada selectModelos()
    // exitoso. Necesario porque QSqlTableModel::select() hace
    // beginResetModel()/endResetModel() y eso BORRA el estado de
    // las secciones del QHeaderView (hideColumn, resizeSection…).
    // Si la BD se cae y select() falla, columnCount()==0 y la vista
    // pierde todas las columnas; al reconectar hay que re-ocultarlas.
    // ============================================================
    void configureTableColumns();

    void setConnectionActionsEnabled(bool enabled);

    QString      m_activeSearchTerm;
    QSet<int>    m_searchMatchIds;
    bool         m_searchActive = false;
    void applySearchHighlight(bool scrollToFirst);
    void clearSearchHighlight();

#ifdef Q_OS_WIN
    taskBarProgressHelper *taskBarHelper = nullptr;
#endif
};

#endif // MAINWINDOW_H