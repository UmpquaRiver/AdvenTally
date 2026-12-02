// SPDX-License-Identifier: GPL-3.0-or-later
#include "rowmodel.h"

#include <QSet>

namespace {
constexpr int kFirstRole = Qt::UserRole + 1;
}

RowModel::RowModel(QByteArray keyRole, QList<QByteArray> roles, QObject *parent)
    : QAbstractListModel(parent), m_keyName(QString::fromLatin1(keyRole)), m_roles(std::move(roles))
{
    if (!m_roles.contains(keyRole))
        m_roles.prepend(keyRole);
}

int RowModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QVariant RowModel::data(const QModelIndex &index, int role) const
{
    const int r = index.row();
    const auto roleIndex = role - kFirstRole;
    if (r < 0 || r >= count() || roleIndex < 0 || roleIndex >= m_roles.size())
        return {};
    return m_rows.at(r).value(QString::fromLatin1(m_roles.at(roleIndex)));
}

QHash<int, QByteArray> RowModel::roleNames() const
{
    QHash<int, QByteArray> names;
    for (qsizetype i = 0; i < m_roles.size(); ++i)
        names.insert(kFirstRole + static_cast<int>(i), m_roles.at(i));
    return names;
}

QVariantMap RowModel::get(const QVariant &key) const
{
    const int i = indexOfKey(key);
    return i < 0 ? QVariantMap() : m_rows.at(i);
}

int RowModel::indexOfKey(const QVariant &key, int from) const
{
    for (int i = from; i < count(); ++i)
        if (keyOf(m_rows.at(i)) == key)
            return i;
    return -1;
}

void RowModel::setRows(QList<QVariantMap> rows)
{
    const int before = count();

    // 1. Remove rows whose key is gone.
    QSet<QString> keep;
    for (const auto &r : rows)
        keep.insert(keyOf(r).toString());
    for (int i = count() - 1; i >= 0; --i) {
        if (keep.contains(keyOf(m_rows.at(i)).toString()))
            continue;
        beginRemoveRows({}, i, i);
        m_rows.removeAt(i);
        endRemoveRows();
    }

    // 2. Walk the new order: update in place, move or insert.
    for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
        const QVariant key = keyOf(rows.at(i));
        if (i < count() && keyOf(m_rows.at(i)) == key) {
            if (m_rows.at(i) != rows.at(i)) {
                QList<int> changed;
                for (qsizetype r = 0; r < m_roles.size(); ++r) {
                    const QString name = QString::fromLatin1(m_roles.at(r));
                    if (m_rows.at(i).value(name) != rows.at(i).value(name))
                        changed.append(kFirstRole + static_cast<int>(r));
                }
                m_rows[i] = rows.at(i);
                emit dataChanged(index(i), index(i), changed);
            }
            continue;
        }
        const int found = indexOfKey(key, i + 1);
        if (found >= 0) {
            beginMoveRows({}, found, found, {}, i);
            m_rows.move(found, i);
            endMoveRows();
            --i; // compare again, now in place
            continue;
        }
        beginInsertRows({}, i, i);
        m_rows.insert(i, rows.at(i));
        endInsertRows();
    }

    if (count() != before)
        emit countChanged();
}
