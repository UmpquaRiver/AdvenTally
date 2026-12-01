// SPDX-License-Identifier: GPL-3.0-or-later
#include "tally/tallyengine.h"

#include <QVarLengthArray>

using namespace Qt::StringLiterals;

namespace adv {

namespace {

const SourceInput *findInput(const QList<SourceInput> &inputs, const QString &key)
{
    for (const auto &in : inputs)
        if (in.key == key)
            return &in;
    return nullptr;
}

} // namespace

QString effectiveStationName(const Station &station, const AppConfig &config,
                             const QHash<QString, SourceState> &sources)
{
    if (!station.name.trimmed().isEmpty())
        return station.name;
    if (!station.bindings.isEmpty()) {
        const Binding &b = station.bindings.first();
        const auto it = sources.constFind(b.sourceId);
        if (it != sources.cend())
            if (const auto *in = findInput(it->inputs, b.inputKey); in && !in->longName.isEmpty())
                return in->longName;
        if (const auto *in = findInput(config.lastKnownInputs.value(b.sourceId), b.inputKey);
            in && !in->longName.isEmpty())
            return in->longName;
    }
    return u"Camera %1"_s.arg(station.number);
}

TallyView computeTally(const AppConfig &config, const QHash<QString, SourceState> &sources)
{
    TallyView view;
    for (const auto &s : sources)
        if (s.status == SourceStatus::Connected && s.tally.inTransition)
            view.inTransition = true;

    view.stations.reserve(config.stations.size());
    for (const auto &st : config.stations) {
        QVarLengthArray<BindingTally, 4> bindings;
        for (const auto &b : st.bindings) {
            BindingTally bt;
            const auto it = sources.constFind(b.sourceId);
            if (it != sources.cend() && it->status == SourceStatus::Connected) {
                bt.sourceConnected = true;
                const auto flags = it->tally.byInput.value(b.inputKey);
                bt.program = flags.program;
                bt.preview = flags.preview;
            }
            bindings.append(bt);
        }
        StationView v;
        v.number = st.number;
        v.name = effectiveStationName(st, config, sources);
        v.showOnTally = st.showOnTally;
        v.commsEnabled = st.commsEnabled;
        v.state = resolveStationTally(std::span<const BindingTally>(bindings.data(), static_cast<std::size_t>(bindings.size())));
        view.stations.append(v);
    }
    return view;
}

} // namespace adv
