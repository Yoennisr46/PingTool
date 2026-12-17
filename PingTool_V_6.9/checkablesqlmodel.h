// checkablesqlmodel.h
#ifndef CHECKABLESQLMODEL_H
#define CHECKABLESQLMODEL_H
#pragma once
#include <QSqlTableModel>
#include <QSet>
#include "equiposcolumns.h"

class CheckableSqlModel : public QSqlTableModel {
    Q_OBJECT
public:
    using QSqlTableModel::QSqlTableModel;

    Qt::ItemFlags flags(const QModelIndex &index) const override {
        Qt::ItemFlags f = QSqlTableModel::flags(index);
        if (index.column() == EquiposColumn::Check)
            f |= Qt::ItemIsUserCheckable;
        return f;
    }

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override {
        if (index.column() == EquiposColumn::Check) {
            if (role == Qt::CheckStateRole)
                return m_checkedIds.contains(idAt(index.row()))
                           ? Qt::Checked : Qt::Unchecked;
            if (role == Qt::DisplayRole || role == Qt::EditRole)
                return QVariant();
        }

        // [NEW] Prefijo visual para el estado de alarma.
        // -------------------------------------------------------
        // El valor SUBYACENTE en la BD NO cambia: sigue siendo
        // exactamente "Alarma activa" / "Alarma desactivada" / NULL.
        // Solo se enriquece lo que se MUESTRA en la tabla principal.
        // Como el texto original va como substring, la búsqueda
        // (`contains("alarma activa")`) sigue funcionando y el
        // `QSqlTableModel::sort()` (que ordena por SQL, no por
        // DisplayRole) tampoco se ve afectado.
        // -------------------------------------------------------
        if (index.column() == EquiposColumn::Alarm && role == Qt::DisplayRole) {
            const QString raw = QSqlTableModel::data(index, Qt::DisplayRole).toString();
            if (raw.compare(QStringLiteral("Alarma activa"),
                            Qt::CaseInsensitive) == 0)
                return QStringLiteral("\u26A0 Alarma activa");      // ⚠
            if (raw.compare(QStringLiteral("Alarma desactivada"),
                            Qt::CaseInsensitive) == 0)
                return QStringLiteral("\U0001F515 Alarma desactivada"); // 🔕
            return raw;
        }

        return QSqlTableModel::data(index, role);
    }

    bool setData(const QModelIndex &index, const QVariant &value, int role) override {
        if (index.column() == EquiposColumn::Check && role == Qt::CheckStateRole) {
            const int id = idAt(index.row());
            if (value.toInt() == Qt::Checked)
                m_checkedIds.insert(id);
            else
                m_checkedIds.remove(id);
            emit dataChanged(index, index, {Qt::CheckStateRole});
            return true;
        }
        return QSqlTableModel::setData(index, value, role);
    }

    int  idAt(int row) const { return index(row, EquiposColumn::Id).data().toInt(); }
    QList<int> checkedIds() const { return m_checkedIds.values(); }
    bool hasChecks() const { return !m_checkedIds.isEmpty(); }

    void clearChecks() {
        if (m_checkedIds.isEmpty()) return;
        m_checkedIds.clear();
        if (rowCount() > 0)
            emit dataChanged(index(0, EquiposColumn::Check),
                             index(rowCount() - 1, EquiposColumn::Check),
                             {Qt::CheckStateRole});
    }

protected:
    QString selectStatement() const override {
        QString stmt = QSqlTableModel::selectStatement();
        if (!stmt.contains("ORDER BY", Qt::CaseInsensitive)) {
            stmt += " ORDER BY " + EquiposColumn::ipToIntExpr();
        }
        return stmt;
    }

private:
    QSet<int> m_checkedIds;
};
#endif // CHECKABLESQLMODEL_H