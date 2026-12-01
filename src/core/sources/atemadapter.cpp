// SPDX-License-Identifier: GPL-3.0-or-later
#include "sources/atemadapter.h"

using namespace Qt::StringLiterals;

namespace adv {

AtemAdapter::AtemAdapter(QObject *parent)
    : SourceAdapter(parent), m_conn(new atem::AtemConnection(this))
{
    connect(m_conn, &atem::AtemConnection::statusChanged, this, &AtemAdapter::onStatus);
    connect(m_conn, &atem::AtemConnection::stateChanged, this, &AtemAdapter::onState);
    connect(m_conn, &atem::AtemConnection::errorOccurred, this, [this](const QString &msg) {
        if (m_conn->status() != atem::AtemConnection::Status::Connected)
            emit statusChanged(SourceStatus::Connecting, msg);
    });
}

void AtemAdapter::doStart(const QVariantMap &params)
{
    const QString host = params.value(u"host"_s).toString().trimmed();
    const int port = params.value(u"port"_s, int(atem::kDefaultPort)).toInt();
    m_meIndex = std::max(0, params.value(u"meIndex"_s).toInt());
    m_tallySent = false;
    m_lastInputs.clear();
    if (host.isEmpty()) {
        emit statusChanged(SourceStatus::Failed, u"No switcher address set"_s);
        return;
    }
    m_conn->connectTo(host, (port > 0 && port < 65536) ? static_cast<quint16>(port) : atem::kDefaultPort);
}

void AtemAdapter::doStop()
{
    m_conn->disconnectFrom();
}

void AtemAdapter::onStatus(atem::AtemConnection::Status status)
{
    using S = atem::AtemConnection::Status;
    switch (status) {
    case S::Disconnected:
        emit statusChanged(SourceStatus::Disabled, QString());
        break;
    case S::Connecting:
        m_tallySent = false;
        emit statusChanged(SourceStatus::Connecting, QString());
        break;
    case S::Connected:
        publishAll();
        emit statusChanged(SourceStatus::Connected, m_conn->state().productName);
        break;
    }
}

void AtemAdapter::onState(unsigned changes)
{
    if (m_conn->status() != atem::AtemConnection::Status::Connected)
        return;
    if (changes & (atem::InputsChanged | atem::InitCompleted)) {
        auto inputs = bindableInputs(m_conn->state());
        if (inputs != m_lastInputs) {
            m_lastInputs = inputs;
            emit inputsChanged(inputs);
        }
    }
    if (changes & (atem::MixEffectChanged | atem::TallyChanged | atem::InitCompleted | atem::InfoChanged)) {
        auto tally = tallyFor(m_conn->state(), m_meIndex);
        if (!m_tallySent || tally != m_lastTally) {
            m_lastTally = tally;
            m_tallySent = true;
            emit tallyChanged(tally);
        }
    }
}

void AtemAdapter::publishAll()
{
    m_lastInputs = bindableInputs(m_conn->state());
    emit inputsChanged(m_lastInputs);
    m_lastTally = tallyFor(m_conn->state(), m_meIndex);
    m_tallySent = true;
    emit tallyChanged(m_lastTally);
}

QList<SourceInput> AtemAdapter::bindableInputs(const atem::SwitcherState &state)
{
    QList<SourceInput> out;
    for (const auto &[id, info] : state.inputs) {
        const bool external = info.internalPortType == 0;
        if (!external && !(id >= 1 && id <= 40))
            continue;
        out.append({QString::number(id),
                    info.longName.isEmpty() ? u"Input %1"_s.arg(id) : info.longName,
                    info.shortName.isEmpty() ? QString::number(id) : info.shortName});
    }
    return out; // std::map: already sorted by id
}

SourceTally AtemAdapter::tallyFor(const atem::SwitcherState &state, int meIndex)
{
    SourceTally t;
    const auto me = static_cast<std::size_t>(meIndex);
    if (me < state.mixEffects.size())
        t.inTransition = state.mixEffects[me].inTransition;

    if (meIndex == 0 && !state.tallyBySource.empty()) {
        for (const auto &[id, flags] : state.tallyBySource)
            if (flags.program || flags.preview)
                t.byInput.insert(QString::number(id), {flags.program, flags.preview});
        return t;
    }

    if (me >= state.mixEffects.size())
        return t;
    const auto &m = state.mixEffects[me];
    if (m.program != 0)
        t.byInput[QString::number(m.program)].program = true;
    if (m.preview != 0) {
        auto &f = t.byInput[QString::number(m.preview)];
        f.preview = true;
        if (m.inTransition)
            f.program = true; // the incoming source is already on air
    }
    return t;
}

} // namespace adv
