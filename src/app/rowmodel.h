// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QQmlEngine>
#include <QVariantMap>

/**
 * A list model of plain rows (one QVariantMap each) for QML views.
 *
 * Every snapshot from the core replaces the rows, but views must not
 * rebuild their delegates each time (that would drop focus, open popups and
 * scroll positions several times a second during a show). setRows() diffs
 * by the key role and emits fine-grained insert/remove/dataChanged signals.
 */
class RowModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by CoreHost")
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    RowModel(QByteArray keyRole, QList<QByteArray> roles, QObject *parent = nullptr);

    void setRows(QList<QVariantMap> rows);
    [[nodiscard]] const QList<QVariantMap> &rows() const { return m_rows; }
    [[nodiscard]] int count() const { return static_cast<int>(m_rows.size()); }

    /** The row with this key, or an empty map. */
    Q_INVOKABLE QVariantMap get(const QVariant &key) const;
    Q_INVOKABLE QVariantMap at(int row) const { return m_rows.value(row); }

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

signals:
    void countChanged();

private:
    [[nodiscard]] QVariant keyOf(const QVariantMap &row) const { return row.value(m_keyName); }
    int indexOfKey(const QVariant &key, int from = 0) const;

    QString m_keyName;
    QList<QByteArray> m_roles;
    QList<QVariantMap> m_rows;
};
