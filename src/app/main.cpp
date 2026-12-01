// SPDX-License-Identifier: GPL-3.0-or-later
#include "corehost.h"
#include "headless.h"
#include "config/paths.h"
#include "version.h"

#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QImage>
#include <QQuickWindow>
#include <QTimer>

#include <cstdio>

using namespace Qt::StringLiterals;

namespace {

/**
 * --smoke-test: load the UI, wait for the first rendered frame, exit 0.
 * Exits 1 if QML fails to load or nothing renders within the timeout.
 * CI runs this on every OS to prove the packaged app really starts.
 */
void armSmokeTest(QQmlApplicationEngine &engine, const QString &screenshotPath, int delayMs)
{
    QTimer::singleShot(15000 + delayMs, qApp, [] {
        std::fputs("smoke-test: FAILED (no frame rendered within 15 s)\n", stderr);
        QCoreApplication::exit(1);
    });

    const auto roots = engine.rootObjects();
    auto *window = roots.isEmpty() ? nullptr : qobject_cast<QQuickWindow *>(roots.first());
    if (!window) {
        std::fputs("smoke-test: FAILED (root object is not a window)\n", stderr);
        QTimer::singleShot(0, qApp, [] { QCoreApplication::exit(1); });
        return;
    }
    // Optionally let the core settle first (e.g. connect to a simulator),
    // then wait for the next rendered frame.
    QTimer::singleShot(delayMs, window, [window, screenshotPath] {
        QObject::connect(window, &QQuickWindow::frameSwapped, qApp, [window, screenshotPath] {
            if (!screenshotPath.isEmpty() && !window->grabWindow().save(screenshotPath)) {
                std::fputs("smoke-test: FAILED (could not save screenshot)\n", stderr);
                QCoreApplication::exit(1);
                return;
            }
            std::printf("smoke-test: ok (AdvenTally %s, Qt %s)\n", adv::kVersion.data(), qVersion());
            std::fflush(stdout);
            QCoreApplication::exit(0);
        }, Qt::SingleShotConnection);
        window->update();
    });
}

} // namespace

int main(int argc, char *argv[])
{
    if (adv::wantsHeadless(argc, argv))
        return adv::runHeadless(argc, argv);

    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(u"AdvenTally"_s);
    QGuiApplication::setOrganizationName(u"AdvenTally"_s);
    QGuiApplication::setOrganizationDomain(u"adventally.org"_s);
    QGuiApplication::setApplicationVersion(QString(adv::kVersion));

    QCommandLineParser parser;
    parser.setApplicationDescription(u"Tally lights, messaging and talkback for live video production."_s);
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption smokeTest(u"smoke-test"_s, u"Start, render one frame, and exit (CI check)."_s);
    parser.addOption(smokeTest);
    const QCommandLineOption screenshot(u"screenshot"_s, u"With --smoke-test: save the first frame to <file>."_s, u"file"_s);
    parser.addOption(screenshot);
    const QCommandLineOption smokeDelay(u"smoke-delay"_s, u"With --smoke-test: wait <ms> before capturing."_s, u"ms"_s, u"0"_s);
    parser.addOption(smokeDelay);
    const QCommandLineOption configOpt(u"config"_s, u"Use this config.json (chat.json goes next to it)."_s, u"file"_s);
    parser.addOption(configOpt);
    const QCommandLineOption portOpt(u"port"_s, u"Web remote port (overrides the configured port)."_s, u"port"_s);
    parser.addOption(portOpt);
    parser.process(app);

    // One consistent desktop look on Windows, macOS and Linux.
    QQuickStyle::setStyle(u"Fusion"_s);

    // The core runs on its own thread; declared before the engine so it outlives the UI.
    adv::Core::Options options;
    if (parser.isSet(configOpt)) {
        options.configPath = QFileInfo(parser.value(configOpt)).absoluteFilePath();
        options.chatPath = QFileInfo(options.configPath).absoluteDir().filePath(u"chat.json"_s);
    } else {
        const QString dataDir = adv::defaultDataDir();
        options.configPath = QDir(dataDir).filePath(u"config.json"_s);
        options.chatPath = QDir(dataDir).filePath(u"chat.json"_s);
        adv::importV1ConfigIfFirstRun(options.configPath);
    }
    if (const uint p = parser.value(portOpt).toUInt(); p > 0 && p < 65536)
        options.port = static_cast<quint16>(p);
    CoreHost core;
    core.start(options); // a busy web port is reported in the UI, not fatal

    QQmlApplicationEngine engine;
    engine.setInitialProperties({{u"appVersion"_s, QString(adv::kVersion)},
                                 {u"core"_s, QVariant::fromValue(&core)}});
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule(u"AdvenTally"_s, u"Main"_s);
    if (engine.rootObjects().isEmpty())
        return 1;

    if (parser.isSet(smokeTest))
        armSmokeTest(engine, parser.value(screenshot), parser.value(smokeDelay).toInt());

    return QGuiApplication::exec();
}
