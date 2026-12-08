// SPDX-License-Identifier: GPL-3.0-or-later
//
// Headless modes: the core without any UI.
//
//   --headless   serve tally to remotes (e.g. on a small always-on box)
//   --test-mode  as headless, but bound to 127.0.0.1 and driven by JSON
//                commands on stdin (docs/testing.md). Exits when stdin closes.
#include "headless.h"

#include "config/paths.h"
#include "core.h"
#include "talk/talkservice.h"
#include "version.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <cstdio>
#include <iostream>
#include <string>
#include <thread>

using namespace Qt::StringLiterals;

namespace adv {

namespace {

void handleCommand(Core &core, const QByteArray &line)
{
    QJsonParseError err{};
    const QJsonObject cmd = QJsonDocument::fromJson(line, &err).object();
    if (err.error != QJsonParseError::NoError) {
        std::fprintf(stderr, "test-mode: bad command: %s\n", line.constData());
        return;
    }
    const QString name = cmd.value("cmd"_L1).toString();
    if (name == "sendChat"_L1) {
        const QString text = cmd.value("text"_L1).toString();
        const QJsonValue targets = cmd.value("targets"_L1);
        if (targets.isArray()) {
            QList<int> stations;
            for (const auto &t : targets.toArray())
                stations.append(t.toInt());
            core.sendChatTo(stations, text);
        } else {
            core.sendChatToAll(text);
        }
    } else if (name == "clearChat"_L1) {
        core.clearChat();
    } else if (name == "setStations"_L1) {
        QList<Core::StationFlags> flags;
        for (const auto &v : cmd.value("stations"_L1).toArray()) {
            const QJsonObject o = v.toObject();
            Core::StationFlags f;
            f.number = o.value("number"_L1).toInt();
            if (o.contains("showOnTally"_L1))
                f.showOnTally = o.value("showOnTally"_L1).toBool();
            if (o.contains("commsEnabled"_L1))
                f.commsEnabled = o.value("commsEnabled"_L1).toBool();
            flags.append(f);
        }
        core.updateStationFlags(flags);
    } else if (name == "talk"_L1) {
        // No microphone in test mode: a 440 Hz tone.
        QList<int> stations;
        for (const auto &t : cmd.value("targets"_L1).toArray())
            stations.append(t.toInt());
        core.talk().setTestTone(true);
        core.setTalking(cmd.value("on"_L1).toBool(), stations);
    } else if (name == "disconnectSources"_L1) {
        core.stopSources();
    } else if (name == "assignStation"_L1 || name == "kick"_L1) {
        // Remotes are addressed by their v2 clientId (stable across reconnects).
        const QString clientId = cmd.value("clientId"_L1).toString();
        std::optional<int> connection;
        for (const auto &c : core.snapshot().clients)
            if (c.clientId == clientId)
                connection = c.connectionId;
        if (!connection) {
            std::fprintf(stderr, "test-mode: no client \"%s\"\n", qPrintable(clientId));
            return;
        }
        if (name == "kick"_L1) {
            core.disconnectClient(*connection);
        } else {
            const QJsonValue station = cmd.value("station"_L1);
            core.assignClientStation(*connection, station.isDouble() ? std::optional<int>(station.toInt()) : std::nullopt);
        }
    } else {
        std::fprintf(stderr, "test-mode: unknown command \"%s\"\n", qPrintable(name));
    }
}

/** Reads stdin on a plain thread (portable: no QSocketNotifier on Windows pipes). */
void startStdinReader(Core &core)
{
    std::thread([&core] {
        std::string line;
        while (std::getline(std::cin, line)) {
            QByteArray bytes = QByteArray::fromStdString(line).trimmed();
            if (bytes.isEmpty())
                continue;
            QMetaObject::invokeMethod(&core, [&core, bytes] { handleCommand(core, bytes); }, Qt::QueuedConnection);
        }
        QMetaObject::invokeMethod(qApp, [] { QCoreApplication::quit(); }, Qt::QueuedConnection);
    }).detach();
}

} // namespace

bool wantsHeadless(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i) {
        const std::string_view a(argv[i]);
        if (a == "--headless" || a == "--test-mode")
            return true;
    }
    return false;
}

int runHeadless(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(u"AdvenTally"_s);
    QCoreApplication::setOrganizationName(u"AdvenTally"_s);
    QCoreApplication::setApplicationVersion(QString(kVersion));

    QCommandLineParser parser;
    parser.setApplicationDescription(u"AdvenTally core without UI."_s);
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption headless(u"headless"_s, u"Run without UI."_s);
    const QCommandLineOption testMode(u"test-mode"_s, u"Headless on 127.0.0.1, commands on stdin (for tests)."_s);
    const QCommandLineOption port(u"port"_s, u"Web remote port (default: from config, 8080)."_s, u"port"_s);
    const QCommandLineOption config(u"config"_s, u"Path of config.json."_s, u"file"_s);
    const QCommandLineOption listen(u"listen"_s, u"Address to listen on (default: all)."_s, u"address"_s);
    parser.addOptions({headless, testMode, port, config, listen});
    parser.process(app);

    const bool test = parser.isSet(testMode);
    const QString dataDir = defaultDataDir();

    Core::Options opts;
    opts.configPath = parser.isSet(config) ? parser.value(config) : QDir(dataDir).filePath(u"config.json"_s);
    opts.chatPath = test ? QString() : QDir(dataDir).filePath(u"chat.json"_s);
    opts.listenAddress = test ? QHostAddress(QHostAddress::LocalHost) : QHostAddress(QHostAddress::Any);
    if (parser.isSet(listen))
        opts.listenAddress = QHostAddress(parser.value(listen));
    if (parser.isSet(port)) {
        bool ok = false;
        const uint p = parser.value(port).toUInt(&ok);
        if (!ok || p == 0 || p > 65535) {
            std::fprintf(stderr, "Invalid --port\n");
            return 2;
        }
        opts.port = static_cast<quint16>(p);
    }

    if (!test && !parser.isSet(config)) {
        const QString imported = importV1ConfigIfFirstRun(opts.configPath);
        if (!imported.isEmpty())
            std::printf("Imported v1 configuration from %s\n", qPrintable(imported));
    }

    Core core(opts);
    QString error;
    if (!core.start(&error)) {
        std::fprintf(stderr, "%s\n", qPrintable(error));
        return 1;
    }
    std::printf("AdvenTally %s %s on port %u (config: %s)\n", kVersion.data(),
                test ? "test mode" : "headless", unsigned(core.webPort()), qPrintable(opts.configPath));
    if (!test)
        for (const auto &ip : lanIPv4Addresses())
            std::printf("  Tally remote: http://%s:%u/\n", qPrintable(ip), unsigned(core.webPort()));
    std::fflush(stdout);

    if (test)
        startStdinReader(core);
    return app.exec();
}

} // namespace adv
