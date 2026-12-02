// SPDX-License-Identifier: GPL-3.0-or-later
//
// source-sim: pretend to be a tally source, to try AdvenTally's vMix, OBS
// and TSL support without the real thing. Program and preview step through
// the cameras every few seconds.
//
//   source-sim vmix [--port 8099]
//   source-sim obs  [--port 4455] [--password secret]
//   source-sim tsl  [--target 127.0.0.1:8900] [--tcp] [--v31]
#include "simulators.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QTextStream>
#include <QTimer>

using namespace adv;
using namespace Qt::StringLiterals;

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCommandLineParser cli;
    cli.setApplicationDescription(u"Pretend to be vMix, OBS or a TSL sender for AdvenTally."_s);
    cli.addHelpOption();
    cli.addPositionalArgument(u"kind"_s, u"vmix, obs or tsl"_s);
    cli.addOption({u"port"_s, u"Port to listen on (vmix, obs)."_s, u"port"_s});
    cli.addOption({u"password"_s, u"OBS password."_s, u"password"_s});
    cli.addOption({u"target"_s, u"Where to send TSL (host:port)."_s, u"target"_s, u"127.0.0.1:8900"_s});
    cli.addOption({u"tcp"_s, u"TSL over TCP instead of UDP."_s});
    cli.addOption({u"v31"_s, u"TSL 3.1 instead of 5.0."_s});
    cli.addOption({u"cameras"_s, u"Number of cameras (default 4)."_s, u"n"_s, u"4"_s});
    cli.addOption({u"interval"_s, u"Seconds between cuts (default 3)."_s, u"s"_s, u"3"_s});
    cli.process(app);

    QTextStream out(stdout);
    const QString kind = cli.positionalArguments().value(0);
    const int cameras = std::clamp(cli.value(u"cameras"_s).toInt(), 2, 40);
    int program = 1;
    std::function<void()> show;

    sim::VmixSim vmix;
    sim::ObsSim obs;
    sim::TslSender tsl;

    if (kind == "vmix"_L1) {
        QStringList titles;
        for (int i = 1; i <= cameras; ++i)
            titles.append(u"Camera %1"_s.arg(i));
        vmix.setInputs(titles);
        const auto port = static_cast<quint16>(cli.value(u"port"_s).toUInt());
        if (!vmix.listen(port ? port : vmix::kDefaultPort, QHostAddress::Any)) {
            out << "Cannot listen\n";
            return 1;
        }
        out << "vMix simulator on port " << vmix.port() << Qt::endl;
        show = [&] { vmix.setTally(program, program % cameras + 1); };
    } else if (kind == "obs"_L1) {
        QStringList scenes;
        for (int i = 1; i <= cameras; ++i) {
            scenes.append(u"Camera %1"_s.arg(i));
            obs.setItems(scenes.last(), {{1, u"Cam %1"_s.arg(i), true, false, false}});
        }
        obs.setScenes(scenes);
        obs.setStudioMode(true);
        obs.setPassword(cli.value(u"password"_s));
        const auto port = static_cast<quint16>(cli.value(u"port"_s).toUInt());
        if (!obs.listen(port ? port : obs::kDefaultPort, QHostAddress::Any)) {
            out << "Cannot listen\n";
            return 1;
        }
        out << "OBS simulator on port " << obs.port() << Qt::endl;
        show = [&] {
            obs.setPreview(u"Camera %1"_s.arg(program % cameras + 1));
            obs.setProgram(u"Camera %1"_s.arg(program));
        };
    } else if (kind == "tsl"_L1) {
        const QString target = cli.value(u"target"_s);
        const qsizetype colon = target.lastIndexOf(u':');
        const QHostAddress host(target.left(colon));
        const auto port = static_cast<quint16>(target.mid(colon + 1).toUInt());
        const bool tcp = cli.isSet(u"tcp"_s);
        tsl.setTarget(host, port, tcp ? sim::TslSender::Transport::Tcp : sim::TslSender::Transport::Udp,
                      cli.isSet(u"v31"_s) ? 3 : 5);
        if (tcp && !tsl.connectNow()) {
            out << "Cannot connect to " << target << Qt::endl;
            return 1;
        }
        out << "Sending TSL to " << target << Qt::endl;
        show = [&, tcp] {
            if (tcp && !tsl.isConnected() && !tsl.connectNow(500))
                return;
            for (int i = 1; i <= cameras; ++i)
                tsl.sendDisplay(static_cast<quint16>(i), u"Camera %1"_s.arg(i), i == program,
                                i == program % cameras + 1);
        };
    } else {
        cli.showHelp(1);
    }

    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, [&] {
        program = program % cameras + 1;
        show();
        out << "Program: camera " << program << ", preview: camera " << program % cameras + 1 << Qt::endl;
    });
    show();
    timer.start(std::max(1, cli.value(u"interval"_s).toInt()) * 1000);
    return app.exec();
}
