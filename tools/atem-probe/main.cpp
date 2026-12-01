// SPDX-License-Identifier: GPL-3.0-or-later
//
// atem-probe: connect to an ATEM with AdvenTally's C++ client and print what
// it sees. Phase 0 spike (b): run it against real switchers.
//
//   atem-probe <ip-or-hostname> [--port 9910] [--seconds 30]
//
// Exit code 0 if the handshake and initial state dump completed.
#include "adapters/atem/atemconnection.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QTextStream>
#include <QTime>
#include <QTimer>

using namespace adv::atem;
using namespace Qt::StringLiterals;

namespace {

QTextStream &out()
{
    static QTextStream s(stdout);
    return s;
}

QString stamp()
{
    return QTime::currentTime().toString(u"HH:mm:ss.zzz"_s);
}

QString sourceName(const SwitcherState &s, std::uint16_t id)
{
    const auto it = s.inputs.find(id);
    return it == s.inputs.end() ? u"#%1"_s.arg(id) : u"%1 (%2)"_s.arg(it->second.longName).arg(id);
}

void printTally(const SwitcherState &s)
{
    for (std::size_t i = 0; i < s.mixEffects.size(); ++i) {
        const auto &me = s.mixEffects[i];
        out() << stamp() << "  M/E " << (i + 1) << ": PGM " << sourceName(s, me.program)
              << "  PVW " << sourceName(s, me.preview) << (me.inTransition ? "  [in transition]" : "") << Qt::endl;
    }
    QStringList live;
    QStringList standby;
    for (const auto &[id, t] : s.tallyBySource) {
        if (t.program)
            live << sourceName(s, id);
        else if (t.preview)
            standby << sourceName(s, id);
    }
    out() << stamp() << "  switcher tally: LIVE [" << live.join(u", "_s) << "]  STANDBY ["
          << standby.join(u", "_s) << "]" << Qt::endl;
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(u"atem-probe"_s);

    QCommandLineParser parser;
    parser.setApplicationDescription(u"Connect to an ATEM switcher and print its state and tally."_s);
    parser.addHelpOption();
    parser.addPositionalArgument(u"host"_s, u"ATEM IP address or hostname"_s);
    const QCommandLineOption portOpt(u"port"_s, u"UDP port (default 9910)"_s, u"port"_s, u"9910"_s);
    const QCommandLineOption secondsOpt(u"seconds"_s, u"How long to watch (default 30)"_s, u"seconds"_s, u"30"_s);
    parser.addOption(portOpt);
    parser.addOption(secondsOpt);
    parser.process(app);
    if (parser.positionalArguments().size() != 1)
        parser.showHelp(2);

    bool everConnected = false;
    AtemConnection atem;

    QObject::connect(&atem, &AtemConnection::statusChanged, [&](AtemConnection::Status st) {
        out() << stamp() << "  status: " << QVariant::fromValue(st).toString() << Qt::endl;
        if (st != AtemConnection::Status::Connected)
            return;
        everConnected = true;
        const auto &s = atem.state();
        out() << stamp() << "  model: " << s.productName << "  protocol: " << (s.protocolVersion >> 16) << "."
              << (s.protocolVersion & 0xFFFF) << "  M/Es: " << s.mixEffectCount << Qt::endl;
        for (const auto &[id, info] : s.inputs) {
            if (info.internalPortType == 0)
                out() << "             input " << id << ": " << info.longName << " / " << info.shortName << Qt::endl;
        }
    });
    QObject::connect(&atem, &AtemConnection::stateChanged, [&](unsigned changes) {
        if (changes & (MixEffectChanged | TallyChanged))
            printTally(atem.state());
    });
    QObject::connect(&atem, &AtemConnection::errorOccurred, [](const QString &msg) {
        out() << stamp() << "  error: " << msg << Qt::endl;
    });

    atem.connectTo(parser.positionalArguments().constFirst(), static_cast<quint16>(parser.value(portOpt).toUInt()));
    QTimer::singleShot(parser.value(secondsOpt).toInt() * 1000, &app, [&] {
        QCoreApplication::exit(everConnected ? 0 : 1);
    });
    return QCoreApplication::exec();
}
