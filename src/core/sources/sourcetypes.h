// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "domain/source.h"

#include <QList>
#include <QString>
#include <QVariant>

#include <functional>
#include <memory>

namespace adv {

class SourceAdapter;

/** One setting of a source type, as the admin edits it. */
struct SourceParam {
    enum class Kind { Text, Host, Port, Int, Password, Choice };
    struct Choice {
        QVariant value;
        QString label;
    };

    QString key;
    QString label;
    Kind kind = Kind::Text;
    QVariant defaultValue;
    int min = 0; ///< Int and Port
    int max = 0;
    QList<Choice> choices; ///< Choice
    QString placeholder;
    QString help;
    /** Shown only when another setting has a value: {"protocol", "tsl31"}. */
    QString showIfKey;
    QVariant showIfValue;
};

/** A kind of tally source the admin can add. */
struct SourceTypeInfo {
    QString type;        ///< stored in SourceConfig::type
    QString name;        ///< "Blackmagic ATEM"
    QString description; ///< one line for the "Add switcher" dialog
    QList<SourceParam> params;
    /** Where it connects or listens, for the Switchers list: "10.0.0.5 · M/E 1". */
    std::function<QString(const QVariantMap &params)> summary;
    std::function<std::unique_ptr<SourceAdapter>()> create;
};

/** Every source type, in the order the admin sees them. */
[[nodiscard]] const QList<SourceTypeInfo> &sourceTypes();
[[nodiscard]] const SourceTypeInfo *sourceType(const QString &type);

/**
 * Params with every declared setting present and valid: defaults filled in,
 * numbers clamped, unknown choices reset. Keys the type does not declare
 * are kept as they are.
 */
[[nodiscard]] QVariantMap normalizedParams(const QString &type, const QVariantMap &params);

/** The summary line of a configured source ("" for an unknown type). */
[[nodiscard]] QString sourceSummary(const SourceConfig &config);

[[nodiscard]] QString paramKindName(SourceParam::Kind kind);

} // namespace adv
