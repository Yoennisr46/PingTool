// dbconfig.h
#ifndef DBCONFIG_H
#define DBCONFIG_H

#include <QString>

struct DbConfig {
    enum Mode { LocalSqlite, Remote };

    Mode    mode     = LocalSqlite;
    QString driver;
    QString host;
    int     port     = 3306;
    QString dbName;
    QString user;
    QString password;

    void    save() const;
    // [NEW] Variante que devuelve el error real de escritura.
    bool    save(QString *errorOut) const;
    void    saveTo(const QString &path) const;
    static DbConfig load();
    static DbConfig loadFrom(const QString &path);

    void    applyDriverDefaults();
    QString description() const;

    // [NEW] Ruta absoluta y COMPARTIDA del database.db cuando se usa
    // modo SQLite. Debe devolver lo mismo para la app y para el
    // servicio, o estarán abriendo ficheros distintos.
    static QString defaultSqlitePath();
};

#endif // DBCONFIG_H