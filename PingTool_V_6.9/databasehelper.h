// databasehelper.h
#ifndef DATABASEHELPER_H
#define DATABASEHELPER_H

#include <QString>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QVariant>
#include <QDateTime>
#include <QVector>

class DatabaseHelper {
public:
    DatabaseHelper();
    ~DatabaseHelper();
    bool validateUser(const QString &username, const QByteArray &passwordHash);
    bool getAdministeredIPs(QVector<QString> &ipList);
    bool updateEquipmentState(const QString &ip, const QString &state, const QDateTime &timestamp);
    QSqlDatabase getDatabase();

    // [NEW] Verifica con SELECT 1 que la conexión responde; si no,
    // cierra y reabre el QSqlDatabase. Preserva los QSqlTableModel
    // (referencian por nombre, no por handle). Idempotente.
    bool ensureConnected();

    QString getFullName(const QString &username);

    static void ensureDatabaseSchema(QSqlDatabase &db);

    static QString getSetting(QSqlDatabase &db, const QString &key,
                              const QString &defaultValue = {});

    static bool setSetting(QSqlDatabase &db, const QString &key,
                           const QString &value,
                           QString *errorOut = nullptr);

    static bool repairSettingsTable(QSqlDatabase &db,
                                    QString *errorOut = nullptr);

    struct SettingEntry {
        QString key;
        QString value;
        QString description;
    };
    static QVector<SettingEntry> getAllSettings(QSqlDatabase &db);

    static int  getMonitorCount(QSqlDatabase &db);
    static bool incrementMonitorCount(QSqlDatabase &db, QString *errorOut = nullptr);
    static bool resetMonitorCount(QSqlDatabase &db, QString *errorOut = nullptr);

    static bool resetDatabase(QSqlDatabase &db,
                              const QString &keepUser,
                              QString *errorOut = nullptr);

private:
    QSqlDatabase db;
    QString m_connectionName;
};

int convertTimeToSeconds(const QString &timeStr);
QString convertSecondsToTime(int totalSecs);

#endif // DATABASEHELPER_H