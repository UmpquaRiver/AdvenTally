// SPDX-License-Identifier: GPL-3.0-or-later
#include "sources/sourcetypes.h"

#include "adapters/obs/obsmodel.h"
#include "adapters/vmix/vmixprotocol.h"
#include "sources/atemadapter.h"
#include "sources/obsadapter.h"
#include "sources/simadapter.h"
#include "sources/tsladapter.h"
#include "sources/vmixadapter.h"

#include <QCoreApplication>

using namespace Qt::StringLiterals;

namespace adv {

namespace {

QString tr(const char *text) { return QCoreApplication::translate("adv::SourceTypes", text); }

SourceParam hostParam(const QString &placeholder, const QString &help, const QVariant &def = QString())
{
    SourceParam p;
    p.key = u"host"_s;
    p.label = tr("Address");
    p.kind = SourceParam::Kind::Host;
    p.defaultValue = def;
    p.placeholder = placeholder;
    p.help = help;
    return p;
}

SourceParam portParam(int def, const QString &help = QString())
{
    SourceParam p;
    p.key = u"port"_s;
    p.label = tr("Port");
    p.kind = SourceParam::Kind::Port;
    p.defaultValue = def;
    p.min = 1;
    p.max = 65535;
    p.help = help;
    return p;
}

SourceParam choiceParam(const QString &key, const QString &label, QList<SourceParam::Choice> choices,
                        const QVariant &def)
{
    SourceParam p;
    p.key = key;
    p.label = label;
    p.kind = SourceParam::Kind::Choice;
    p.choices = std::move(choices);
    p.defaultValue = def;
    return p;
}

/** "host" or "host:port" when the port is not the usual one. */
QString hostPort(const QVariantMap &params, int defaultPort)
{
    const QString host = params.value(u"host"_s).toString();
    if (host.isEmpty())
        return tr("no address");
    const int port = params.value(u"port"_s, defaultPort).toInt();
    return port == defaultPort ? host : u"%1:%2"_s.arg(host).arg(port);
}

QList<SourceTypeInfo> buildTypes()
{
    QList<SourceTypeInfo> types;

    {
        SourceTypeInfo t;
        t.type = u"atem"_s;
        t.name = tr("Blackmagic ATEM");
        t.description = tr("Any ATEM switcher on the network (UDP 9910).");
        t.params.append(hostParam(u"192.168.10.240"_s, tr("The IP address shown in ATEM Setup.")));
        t.params.append(choiceParam(u"meIndex"_s, tr("Mix effects bus"),
                                    {{0, tr("M/E 1")}, {1, tr("M/E 2")}, {2, tr("M/E 3")}, {3, tr("M/E 4")}}, 0));
        t.params.last().help = tr("M/E 1 uses the switcher's own tally, including keyers and DSKs.");
        t.summary = [](const QVariantMap &p) {
            const QString host = p.value(u"host"_s).toString();
            return u"%1 · %2"_s.arg(host.isEmpty() ? tr("no address") : host,
                                    tr("M/E %1").arg(p.value(u"meIndex"_s).toInt() + 1));
        };
        t.create = [] { return std::make_unique<AtemAdapter>(); };
        types.append(t);
    }
    {
        SourceTypeInfo t;
        t.type = u"vmix"_s;
        t.name = tr("vMix");
        t.description = tr("vMix on this or another computer, through its TCP API (port 8099).");
        t.params.append(hostParam(u"127.0.0.1"_s, tr("127.0.0.1 if vMix runs on this computer."), u"127.0.0.1"_s));
        t.params.append(portParam(vmix::kDefaultPort));
        t.summary = [](const QVariantMap &p) { return hostPort(p, vmix::kDefaultPort); };
        t.create = [] { return std::make_unique<VmixAdapter>(); };
        types.append(t);
    }
    {
        SourceTypeInfo t;
        t.type = u"obs"_s;
        t.name = tr("OBS Studio");
        t.description = tr("OBS 28 or later, through obs-websocket (Tools → WebSocket Server Settings).");
        t.params.append(hostParam(u"127.0.0.1"_s, tr("127.0.0.1 if OBS runs on this computer."), u"127.0.0.1"_s));
        t.params.append(portParam(obs::kDefaultPort));
        SourceParam password;
        password.key = u"password"_s;
        password.label = tr("Password");
        password.kind = SourceParam::Kind::Password;
        password.defaultValue = QString();
        password.help = tr("From “Show Connect Info” in OBS. Leave empty if authentication is off.");
        t.params.append(password);
        t.summary = [](const QVariantMap &p) { return hostPort(p, obs::kDefaultPort); };
        t.create = [] { return std::make_unique<ObsAdapter>(); };
        types.append(t);
    }
    {
        SourceTypeInfo t;
        t.type = u"tsl"_s;
        t.name = tr("TSL UMD listener");
        t.description = tr("Receives TSL 3.1 or 5.0 tally from a mixer, router or Companion.");
        t.params.append(choiceParam(u"protocol"_s, tr("Protocol"),
                                    {{u"tsl50"_s, tr("TSL 5.0")}, {u"tsl31"_s, tr("TSL 3.1")}}, u"tsl50"_s));
        t.params.append(choiceParam(u"transport"_s, tr("Transport"),
                                    {{u"udp"_s, tr("UDP")}, {u"tcp"_s, tr("TCP (the sender connects to AdvenTally)")}},
                                    u"udp"_s));
        t.params.append(portParam(8900, tr("Point the sender at this computer's address and this port.")));
        auto v31 = [](SourceParam p) {
            p.showIfKey = u"protocol"_s;
            p.showIfValue = u"tsl31"_s;
            return p;
        };
        QList<SourceParam::Choice> bits{{1, tr("Tally 1")}, {2, tr("Tally 2")}, {3, tr("Tally 3")}, {4, tr("Tally 4")}};
        t.params.append(v31(choiceParam(u"programTally"_s, tr("Program is"), bits, 1)));
        bits.prepend({0, tr("None")});
        t.params.append(v31(choiceParam(u"previewTally"_s, tr("Preview is"), bits, 2)));
        auto lamp = choiceParam(u"lamp"_s, tr("Lamp"),
                                {{u"any"_s, tr("Any lamp")},
                                 {u"left"_s, tr("Left lamp")},
                                 {u"text"_s, tr("Text tally")},
                                 {u"right"_s, tr("Right lamp")}},
                                u"any"_s);
        lamp.help = tr("Red means program, green preview, amber both.");
        lamp.showIfKey = u"protocol"_s;
        lamp.showIfValue = u"tsl50"_s;
        t.params.append(lamp);
        SourceParam timeout;
        timeout.key = u"timeout"_s;
        timeout.label = tr("Lost after (s)");
        timeout.kind = SourceParam::Kind::Int;
        timeout.defaultValue = 0;
        timeout.min = 0;
        timeout.max = 3600;
        timeout.help = tr("Seconds without data before tally shows as unknown. 0: never, for senders that only send changes.");
        t.params.append(timeout);
        t.summary = [](const QVariantMap &p) {
            return u"%1 · %2 %3"_s.arg(p.value(u"protocol"_s).toString() == "tsl31"_L1 ? tr("TSL 3.1") : tr("TSL 5.0"),
                                       p.value(u"transport"_s).toString() == "tcp"_L1 ? u"TCP"_s : u"UDP"_s)
                .arg(p.value(u"port"_s, 8900).toInt());
        };
        t.create = [] { return std::make_unique<TslAdapter>(); };
        types.append(t);
    }
    {
        SourceTypeInfo t;
        t.type = u"sim"_s;
        t.name = tr("Simulator");
        t.description = tr("A pretend switcher for trying AdvenTally without hardware.");
        SourceParam inputs;
        inputs.key = u"inputs"_s;
        inputs.label = tr("Inputs");
        inputs.kind = SourceParam::Kind::Int;
        inputs.defaultValue = 8;
        inputs.min = 1;
        inputs.max = 40;
        t.params.append(inputs);
        t.summary = [](const QVariantMap &p) { return tr("%1 inputs").arg(p.value(u"inputs"_s, 8).toInt()); };
        t.create = [] { return std::make_unique<SimAdapter>(); };
        types.append(t);
    }
    return types;
}

} // namespace

const QList<SourceTypeInfo> &sourceTypes()
{
    static const QList<SourceTypeInfo> types = buildTypes();
    return types;
}

const SourceTypeInfo *sourceType(const QString &type)
{
    for (const auto &t : sourceTypes())
        if (t.type == type)
            return &t;
    return nullptr;
}

QVariantMap normalizedParams(const QString &type, const QVariantMap &params)
{
    const SourceTypeInfo *info = sourceType(type);
    if (!info)
        return params;
    QVariantMap out = params;
    for (const auto &p : info->params) {
        const QVariant raw = params.value(p.key, p.defaultValue);
        switch (p.kind) {
        case SourceParam::Kind::Text:
        case SourceParam::Kind::Password:
            out.insert(p.key, raw.toString());
            break;
        case SourceParam::Kind::Host:
            out.insert(p.key, raw.toString().trimmed());
            break;
        case SourceParam::Kind::Int:
        case SourceParam::Kind::Port: {
            bool ok = false;
            const int v = raw.toString().trimmed().toInt(&ok);
            out.insert(p.key, ok ? std::clamp(v, p.min, p.max) : p.defaultValue.toInt());
            break;
        }
        case SourceParam::Kind::Choice: {
            QVariant chosen = p.defaultValue;
            for (const auto &c : p.choices)
                if (c.value.toString() == raw.toString())
                    chosen = c.value;
            out.insert(p.key, chosen);
            break;
        }
        }
    }
    return out;
}

QString sourceSummary(const SourceConfig &config)
{
    const SourceTypeInfo *info = sourceType(config.type);
    if (!info || !info->summary)
        return QString();
    return info->summary(normalizedParams(config.type, config.params));
}

QString paramKindName(SourceParam::Kind kind)
{
    switch (kind) {
    case SourceParam::Kind::Text: return u"text"_s;
    case SourceParam::Kind::Host: return u"host"_s;
    case SourceParam::Kind::Port: return u"port"_s;
    case SourceParam::Kind::Int: return u"int"_s;
    case SourceParam::Kind::Password: return u"password"_s;
    case SourceParam::Kind::Choice: return u"choice"_s;
    }
    return u"text"_s;
}

std::unique_ptr<SourceAdapter> createSourceAdapter(const QString &type)
{
    const SourceTypeInfo *info = sourceType(type);
    return info && info->create ? info->create() : nullptr;
}

} // namespace adv
