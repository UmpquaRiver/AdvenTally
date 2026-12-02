// SPDX-License-Identifier: GPL-3.0-or-later
//
// Runs the tst_*.qml files in this folder. Each test file gets a fresh,
// running core (two simulated switchers' worth of config, chat not
// persisted) as the context properties `testCore` and `testDesktop`.
#include "corehost.h"
#include "desktop.h"
#include "qrimageprovider.h"

#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlEngineExtensionPlugin>
#include <QSettings>
#include <QTemporaryDir>
#include <QtQuickTest>

using namespace Qt::StringLiterals;

Q_IMPORT_QML_PLUGIN(AdvenTallyPlugin)

class Setup : public QObject {
    Q_OBJECT

public slots:
    void qmlEngineAvailable(QQmlEngine *engine)
    {
        // Window state and preferences (QML Settings) go to a throwaway INI file.
        QCoreApplication::setOrganizationName(u"AdvenTallyTests"_s);
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settingsDir.path());

        // A new core per test file: tests do not see each other's changes.
        m_core.reset();
        m_dir = std::make_unique<QTemporaryDir>();
        QFile cfg(m_dir->filePath(u"config.json"_s));
        if (cfg.open(QIODevice::WriteOnly))
            cfg.write(R"({"schemaVersion": 2,
                "sources": [{"id": "sim-1", "type": "sim", "name": "Studio sim", "params": {"inputs": 4}}]})");
        cfg.close();

        adv::Core::Options options;
        options.configPath = cfg.fileName();
        options.listenAddress = QHostAddress::LocalHost;
        options.port = 0;
        m_core = std::make_unique<CoreHost>();
        m_core->start(options);
        m_desktop = std::make_unique<Desktop>(m_dir->path());

        engine->addImageProvider(u"qr"_s, new QrImageProvider);
        engine->rootContext()->setContextProperty(u"testCore"_s, m_core.get());
        engine->rootContext()->setContextProperty(u"testDesktop"_s, m_desktop.get());
    }

    void cleanupTestCase()
    {
        m_core.reset();
        m_desktop.reset();
        m_dir.reset();
    }

private:
    QTemporaryDir m_settingsDir;
    std::unique_ptr<QTemporaryDir> m_dir;
    std::unique_ptr<CoreHost> m_core;
    std::unique_ptr<Desktop> m_desktop;
};

QUICK_TEST_MAIN_WITH_SETUP(adventally_qml, Setup)

#include "tst_qml.moc"
