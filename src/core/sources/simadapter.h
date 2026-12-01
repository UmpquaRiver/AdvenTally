// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "sources/sourceadapter.h"

namespace adv {

/**
 * A switcher simulated in-process, for demos, UI work and tests without
 * hardware. Params: inputs (count, default 4). Starts with PGM 1, PVW 2.
 *
 * Scripting methods are Q_INVOKABLE so they can be called across threads
 * with QMetaObject::invokeMethod.
 */
class SimAdapter final : public SourceAdapter {
    Q_OBJECT

public:
    using SourceAdapter::SourceAdapter;

    [[nodiscard]] SourceCaps caps() const override { return {}; }

    Q_INVOKABLE void setProgram(const QString &key);
    Q_INVOKABLE void setPreview(const QString &key);
    Q_INVOKABLE void cut();
    Q_INVOKABLE void setInTransition(bool on);
    Q_INVOKABLE void renameInput(const QString &key, const QString &name);
    /** false: behave like a switcher that dropped off the network. */
    Q_INVOKABLE void setOnline(bool online);

protected:
    void doStart(const QVariantMap &params) override;
    void doStop() override;

private:
    void publishTally();

    QList<SourceInput> m_inputs;
    QString m_program;
    QString m_preview;
    bool m_inTransition = false;
    bool m_running = false;
    bool m_online = true;
};

} // namespace adv
