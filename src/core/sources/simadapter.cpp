// SPDX-License-Identifier: GPL-3.0-or-later
#include "sources/simadapter.h"

#include "sources/atemadapter.h"

using namespace Qt::StringLiterals;

namespace adv {

std::unique_ptr<SourceAdapter> createSourceAdapter(const QString &type)
{
    if (type == "atem"_L1)
        return std::make_unique<AtemAdapter>();
    if (type == "sim"_L1)
        return std::make_unique<SimAdapter>();
    return nullptr;
}

void SimAdapter::doStart(const QVariantMap &params)
{
    const int count = std::clamp(params.value(u"inputs"_s, 4).toInt(), 1, 40);
    m_inputs.clear();
    for (int i = 1; i <= count; ++i)
        m_inputs.append({QString::number(i), u"Camera %1"_s.arg(i), u"CAM%1"_s.arg(i)});
    m_program = u"1"_s;
    m_preview = count > 1 ? u"2"_s : QString();
    m_inTransition = false;
    m_running = true;
    if (!m_online) {
        emit statusChanged(SourceStatus::Connecting, QString());
        return;
    }
    emit statusChanged(SourceStatus::Connecting, QString());
    emit inputsChanged(m_inputs);
    publishTally();
    emit statusChanged(SourceStatus::Connected, u"Simulator"_s);
}

void SimAdapter::doStop()
{
    m_running = false;
    emit statusChanged(SourceStatus::Disabled, QString());
}

void SimAdapter::publishTally()
{
    if (!m_running || !m_online)
        return;
    SourceTally t;
    t.inTransition = m_inTransition;
    if (!m_program.isEmpty())
        t.byInput[m_program].program = true;
    if (!m_preview.isEmpty()) {
        auto &f = t.byInput[m_preview];
        f.preview = true;
        if (m_inTransition)
            f.program = true;
    }
    emit tallyChanged(t);
}

void SimAdapter::setProgram(const QString &key)
{
    m_program = key;
    publishTally();
}

void SimAdapter::setPreview(const QString &key)
{
    m_preview = key;
    publishTally();
}

void SimAdapter::cut()
{
    std::swap(m_program, m_preview);
    m_inTransition = false;
    publishTally();
}

void SimAdapter::setInTransition(bool on)
{
    if (!on && m_inTransition) // transition finished: it was a cut in slow motion
        std::swap(m_program, m_preview);
    m_inTransition = on;
    publishTally();
}

void SimAdapter::renameInput(const QString &key, const QString &name)
{
    for (auto &in : m_inputs) {
        if (in.key == key) {
            in.longName = name;
            if (m_running && m_online)
                emit inputsChanged(m_inputs);
            return;
        }
    }
}

void SimAdapter::setOnline(bool online)
{
    if (online == m_online)
        return;
    m_online = online;
    if (!m_running)
        return;
    if (!online) {
        emit statusChanged(SourceStatus::Connecting, u"Simulated outage"_s);
        return;
    }
    emit inputsChanged(m_inputs);
    publishTally();
    emit statusChanged(SourceStatus::Connected, u"Simulator"_s);
}

} // namespace adv
