// equiposcolumns.h
#ifndef EQUIPOSCOLUMNS_H
#define EQUIPOSCOLUMNS_H

#include <QString>

namespace EquiposColumn {
enum {
    Id            = 0,   // oculta
    Check         = 1,   // checkbox "SELECCIONAR"
    OnlineTs      = 2,   // fecha/hora online
    OnlineTotal   = 3,   // tiempo total online
    OfflineTs     = 4,   // fecha/hora offline
    OfflineTotal  = 5,   // tiempo total offline
    Ip            = 6,   // dirección IP
    Descripcion   = 7,   // descripción
    Estado        = 8,   // estado actual (activo / inalcanzable)
    Administrado  = 9,   // estado administrativo
    Alarm         = 10,  // estado de alarma
    AlarmSound    = 11   // estado del sonido (oculta)
};

// Expresión SQLite que convierte 'A.B.C.D' en un entero:
//   A*16777216 + B*65536 + C*256 + D
// Permite un ORDER BY numérico sin registrar funciones C en la conexión.
// Funciona en cualquier versión de SQLite (no requiere extensiones).
inline QString ipToIntExpr(const QString &col = QStringLiteral("ip"))
{
    // rest1 = "B.C.D"  (todo tras el 1er punto)
    // rest2 = "C.D"    (todo tras el 2do punto)
    // rest3 = "D"      (todo tras el 3er punto)
    const QString rest1 = QString("SUBSTR(%1, INSTR(%1, '.') + 1)").arg(col);
    const QString rest2 = QString("SUBSTR(%1, INSTR(%1, '.') + 1)").arg(rest1);
    const QString rest3 = QString("SUBSTR(%1, INSTR(%1, '.') + 1)").arg(rest2);

    const QString a = QString("CAST(SUBSTR(%1, 1, INSTR(%1, '.') - 1) AS INTEGER)").arg(col);
    const QString b = QString("CAST(SUBSTR(%1, 1, INSTR(%1, '.') - 1) AS INTEGER)").arg(rest1);
    const QString c = QString("CAST(SUBSTR(%1, 1, INSTR(%1, '.') - 1) AS INTEGER)").arg(rest2);
    const QString d = QString("CAST(%1 AS INTEGER)").arg(rest3);

    return QString("((%1) * 16777216 + (%2) * 65536 + (%3) * 256 + (%4))")
        .arg(a, b, c, d);
}
}

#endif // EQUIPOSCOLUMNS_H