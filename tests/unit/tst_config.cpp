// SPDX-License-Identifier: GPL-3.0-or-later
#include "config/appconfig.h"
#include "config/configstore.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>

using namespace adv;
using namespace Qt::StringLiterals;

namespace {

QJsonObject parse(const char *json)
{
    return QJsonDocument::fromJson(json).object();
}

void writeFile(const QString &path, const QByteArray &data)
{
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(data);
}

QByteArray readFile(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

const char *kV1 = R"({
  "atemIp": "10.1.10.12", "meIndex": 1,
  "cameras": [
    {"input": 1, "name": "Computer", "enabled": true, "operated": false},
    {"input": 2, "name": "Camera 1", "enabled": true},
    {"input": 3, "name": "Camera 2", "enabled": false},
    {"input": "4", "name": "Camera 3"},
    {"input": 2, "name": "duplicate"},
    {"input": 0, "name": "invalid"},
    {"input": 1000, "name": "too big"}
  ]
})";

} // namespace

class TestConfig : public QObject {
    Q_OBJECT

private slots:
    void detectsV1()
    {
        QVERIFY(isV1Config(parse(kV1)));
        QVERIFY(isV1Config(parse(R"({"atemIp": ""})")));
        QVERIFY(!isV1Config(parse(R"({"schemaVersion": 2, "cameras": []})")));
        QVERIFY(!isV1Config(parse("{}")));
    }

    void migratesV1()
    {
        const AppConfig cfg = migrateV1(parse(kV1));
        QCOMPARE(cfg.schemaVersion, kConfigSchemaVersion);
        QCOMPARE(cfg.sources.size(), 1);
        const SourceConfig &atem = cfg.sources.first();
        QCOMPARE(atem.id, QString(kV1AtemSourceId));
        QCOMPARE(atem.type, u"atem"_s);
        QVERIFY(atem.enabled);
        QCOMPARE(atem.params.value(u"host"_s).toString(), u"10.1.10.12"_s);
        QCOMPARE(atem.params.value(u"meIndex"_s).toInt(), 1);

        QCOMPARE(cfg.stations.size(), 4); // duplicate and out-of-range inputs dropped
        const Station *s1 = cfg.stationByNumber(1);
        QVERIFY(s1);
        QVERIFY(s1->showOnTally);
        QVERIFY(!s1->commsEnabled);
        QVERIFY(s1->name.isEmpty()); // keeps following the switcher
        QCOMPARE(s1->bindings, (QList<Binding>{{QString(kV1AtemSourceId), u"1"_s}}));
        QVERIFY(!s1->id.isNull());

        QVERIFY(cfg.stationByNumber(2)->commsEnabled);   // missing operated inherits enabled=true
        QVERIFY(!cfg.stationByNumber(3)->showOnTally);
        QVERIFY(!cfg.stationByNumber(3)->commsEnabled);  // missing operated inherits enabled=false
        QVERIFY(cfg.stationByNumber(4)->showOnTally);    // string input, defaults

        const auto known = cfg.lastKnownInputs.value(QString(kV1AtemSourceId));
        QCOMPARE(known.size(), 4);
        QCOMPARE(known.first().longName, u"Computer"_s);
    }

    void emptyV1IpGivesDisabledSource()
    {
        const AppConfig cfg = migrateV1(parse(R"({"atemIp": "", "cameras": []})"));
        QCOMPARE(cfg.sources.size(), 1);
        QVERIFY(!cfg.sources.first().enabled);
        QVERIFY(cfg.stations.isEmpty());
    }

    void jsonRoundTrip()
    {
        AppConfig cfg = migrateV1(parse(kV1));
        cfg.webPort = 9090;
        cfg.stationByNumber(2)->name = u"Jib"_s;
        cfg.stationByNumber(2)->color = u"#ff8800"_s;
        const auto back = configFromJson(configToJson(cfg));
        QVERIFY(back);
        QCOMPARE(*back, cfg);
    }

    void rejectsWrongSchemaAndDropsBadEntries()
    {
        QString error;
        QVERIFY(!configFromJson(parse(R"({"schemaVersion": 99})"), &error));
        QVERIFY(error.contains(u"99"_s));

        const auto cfg = configFromJson(parse(R"({
            "schemaVersion": 2, "web": {"port": 70000},
            "sources": [{"id": "a", "type": "atem"}, {"id": "a", "type": "sim"}, {"type": "atem"}],
            "stations": [{"number": 5}, {"number": 5}, {"number": 0}, {"number": 7, "bindings": [{"source": "", "input": "1"}]}]
        })"));
        QVERIFY(cfg);
        QCOMPARE(cfg->webPort, kDefaultWebPort);
        QCOMPARE(cfg->sources.size(), 1);
        QCOMPARE(cfg->stations.size(), 2);
        QVERIFY(cfg->stationByNumber(7)->bindings.isEmpty());

        QCOMPARE(normalizeColor(u" #FF8800 "_s), u"#ff8800"_s);
        QVERIFY(normalizeColor(u"#ff88"_s).isEmpty());
        QVERIFY(normalizeColor(u"orange"_s).isEmpty());
    }

    void storeCreatesDefaultWhenMissing()
    {
        QTemporaryDir dir;
        ConfigStore store(dir.filePath(u"config.json"_s));
        const auto r = store.load();
        QVERIFY(r.createdDefault);
        QCOMPARE(r.config, defaultConfig());
    }

    void storeMigratesAndKeepsV1Copy()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(u"config.json"_s);
        writeFile(path, kV1);
        ConfigStore store(path);
        const auto r = store.load();
        QVERIFY(r.migratedFromV1);
        QVERIFY(store.save(r.config));
        QCOMPARE(readFile(dir.filePath(u"config.v1.json"_s)), QByteArray(kV1));

        ConfigStore again(path);
        const auto r2 = again.load();
        QVERIFY(!r2.migratedFromV1);
        QCOMPARE(r2.config, r.config);
    }

    void storeRotatesBackups()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(u"config.json"_s);
        ConfigStore store(path);
        AppConfig cfg = defaultConfig();
        for (quint16 port = 1; port <= 5; ++port) {
            cfg.webPort = port;
            QVERIFY(store.save(cfg));
        }
        auto portOf = [](const QString &p) {
            return QJsonDocument::fromJson(readFile(p)).object().value("web"_L1).toObject().value("port"_L1).toInt();
        };
        QCOMPARE(portOf(path), 5);
        QCOMPARE(portOf(path + u".1"_s), 4);
        QCOMPARE(portOf(path + u".2"_s), 3);
        QCOMPARE(portOf(path + u".3"_s), 2);
        QVERIFY(!QFile::exists(path + u".4"_s));
    }

    void storeRecoversFromCorruptFile()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(u"config.json"_s);
        ConfigStore store(path);
        AppConfig good = defaultConfig();
        good.webPort = 1234;
        QVERIFY(store.save(good));
        QVERIFY(store.save(good)); // now config.json.1 is a good backup
        writeFile(path, "{ this is not json");

        ConfigStore reopened(path);
        const auto r = reopened.load();
        QVERIFY(r.restoredFromBackup);
        QCOMPARE(r.config.webPort, quint16(1234));
        QVERIFY(!r.warning.isEmpty());
        const auto corrupt = QDir(dir.path()).entryList({u"config.json.corrupt-*"_s});
        QCOMPARE(corrupt.size(), 1);
    }
};

QTEST_GUILESS_MAIN(TestConfig)
#include "tst_config.moc"
