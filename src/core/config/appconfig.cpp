// SPDX-License-Identifier: GPL-3.0-or-later
#include "config/appconfig.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace adv {

const Station *AppConfig::stationByNumber(int number) const
{
    for (const auto &s : stations)
        if (s.number == number)
            return &s;
    return nullptr;
}

Station *AppConfig::stationByNumber(int number)
{
    for (auto &s : stations)
        if (s.number == number)
            return &s;
    return nullptr;
}

const SourceConfig *AppConfig::sourceById(const QString &id) const
{
    for (const auto &s : sources)
        if (s.id == id)
            return &s;
    return nullptr;
}

bool isV1Config(const QJsonObject &json)
{
    return !json.contains("schemaVersion"_L1)
        && (json.contains("cameras"_L1) || json.contains("atemIp"_L1));
}

namespace {

SourceConfig atemSource(const QString &host, int meIndex)
{
    SourceConfig src;
    src.id = QString(kV1AtemSourceId);
    src.type = u"atem"_s;
    src.name = u"ATEM"_s;
    src.enabled = !host.isEmpty();
    src.params = {{u"host"_s, host}, {u"port"_s, 9910}, {u"meIndex"_s, meIndex}};
    return src;
}

bool validNumber(int n)
{
    return n >= kMinStationNumber && n <= kMaxStationNumber;
}

void sortStations(QList<Station> &stations)
{
    std::sort(stations.begin(), stations.end(),
              [](const Station &a, const Station &b) { return a.number < b.number; });
}

} // namespace

AppConfig migrateV1(const QJsonObject &v1)
{
    AppConfig cfg;
    const QString host = v1.value("atemIp"_L1).toString().trimmed();
    const int meIndex = std::max(0, v1.value("meIndex"_L1).toInt());
    cfg.sources.append(atemSource(host, meIndex));

    QSet<int> seen;
    QList<SourceInput> known;
    for (const auto &value : v1.value("cameras"_L1).toArray()) {
        const QJsonObject cam = value.toObject();
        const int input = cam.value("input"_L1).toVariant().toInt();
        if (!validNumber(input) || seen.contains(input))
            continue;
        seen.insert(input);

        Station st;
        st.id = QUuid::createUuid();
        st.number = input;
        // v1: a missing "enabled" means true; a missing "operated" inherits "enabled".
        st.showOnTally = cam.value("enabled"_L1).toBool(true);
        st.commsEnabled = cam.value("operated"_L1).toBool(st.showOnTally);
        st.bindings.append({QString(kV1AtemSourceId), QString::number(input)});
        cfg.stations.append(st);

        const QString name = cam.value("name"_L1).toString();
        if (!name.isEmpty())
            known.append({QString::number(input), name, QString()});
    }
    sortStations(cfg.stations);
    if (!known.isEmpty())
        cfg.lastKnownInputs.insert(QString(kV1AtemSourceId), known);
    return cfg;
}

AppConfig defaultConfig()
{
    AppConfig cfg;
    cfg.sources.append(atemSource(QString(), 0));
    return cfg;
}

QString normalizeColor(const QString &color)
{
    static const QRegularExpression re(u"^#[0-9a-fA-F]{6}$"_s);
    const QString c = color.trimmed();
    return re.match(c).hasMatch() ? c.toLower() : QString();
}

std::optional<AppConfig> configFromJson(const QJsonObject &json, QString *error)
{
    const int version = json.value("schemaVersion"_L1).toInt(-1);
    if (version != kConfigSchemaVersion) {
        if (error)
            *error = u"unsupported schemaVersion %1"_s.arg(version);
        return std::nullopt;
    }

    AppConfig cfg;
    const int port = json.value("web"_L1).toObject().value("port"_L1).toInt(kDefaultWebPort);
    cfg.webPort = (port > 0 && port < 65536) ? static_cast<quint16>(port) : kDefaultWebPort;

    QSet<QString> sourceIds;
    for (const auto &value : json.value("sources"_L1).toArray()) {
        const QJsonObject o = value.toObject();
        SourceConfig src;
        src.id = o.value("id"_L1).toString();
        src.type = o.value("type"_L1).toString();
        if (src.id.isEmpty() || src.type.isEmpty() || sourceIds.contains(src.id))
            continue;
        src.name = o.value("name"_L1).toString(src.id);
        src.enabled = o.value("enabled"_L1).toBool(true);
        src.params = o.value("params"_L1).toObject().toVariantMap();
        sourceIds.insert(src.id);
        cfg.sources.append(src);
    }

    QSet<int> numbers;
    for (const auto &value : json.value("stations"_L1).toArray()) {
        const QJsonObject o = value.toObject();
        Station st;
        st.number = o.value("number"_L1).toInt();
        if (!validNumber(st.number) || numbers.contains(st.number))
            continue;
        st.id = QUuid::fromString(o.value("id"_L1).toString());
        if (st.id.isNull())
            st.id = QUuid::createUuid();
        st.name = o.value("name"_L1).toString();
        st.showOnTally = o.value("showOnTally"_L1).toBool(true);
        st.commsEnabled = o.value("commsEnabled"_L1).toBool(true);
        st.color = normalizeColor(o.value("color"_L1).toString());
        for (const auto &b : o.value("bindings"_L1).toArray()) {
            const QJsonObject bo = b.toObject();
            Binding binding{bo.value("source"_L1).toString(), bo.value("input"_L1).toString()};
            if (!binding.sourceId.isEmpty() && !binding.inputKey.isEmpty())
                st.bindings.append(binding);
        }
        numbers.insert(st.number);
        cfg.stations.append(st);
    }
    sortStations(cfg.stations);

    const QJsonObject known = json.value("lastKnownInputs"_L1).toObject();
    for (auto it = known.begin(); it != known.end(); ++it) {
        QList<SourceInput> inputs;
        for (const auto &v : it.value().toArray()) {
            const QJsonObject o = v.toObject();
            SourceInput in{o.value("key"_L1).toString(), o.value("longName"_L1).toString(),
                           o.value("shortName"_L1).toString()};
            if (!in.key.isEmpty())
                inputs.append(in);
        }
        cfg.lastKnownInputs.insert(it.key(), inputs);
    }
    return cfg;
}

QJsonObject configToJson(const AppConfig &cfg)
{
    QJsonArray sources;
    for (const auto &s : cfg.sources) {
        sources.append(QJsonObject{
            {"id"_L1, s.id},
            {"type"_L1, s.type},
            {"name"_L1, s.name},
            {"enabled"_L1, s.enabled},
            {"params"_L1, QJsonObject::fromVariantMap(s.params)},
        });
    }

    QJsonArray stations;
    for (const auto &st : cfg.stations) {
        QJsonArray bindings;
        for (const auto &b : st.bindings)
            bindings.append(QJsonObject{{"source"_L1, b.sourceId}, {"input"_L1, b.inputKey}});
        QJsonObject o{
            {"id"_L1, st.id.toString(QUuid::WithoutBraces)},
            {"number"_L1, st.number},
            {"name"_L1, st.name},
            {"showOnTally"_L1, st.showOnTally},
            {"commsEnabled"_L1, st.commsEnabled},
            {"bindings"_L1, bindings},
        };
        if (!st.color.isEmpty())
            o.insert("color"_L1, st.color);
        stations.append(o);
    }

    QJsonObject known;
    for (auto it = cfg.lastKnownInputs.begin(); it != cfg.lastKnownInputs.end(); ++it) {
        QJsonArray inputs;
        for (const auto &in : it.value())
            inputs.append(QJsonObject{{"key"_L1, in.key}, {"longName"_L1, in.longName},
                                      {"shortName"_L1, in.shortName}});
        known.insert(it.key(), inputs);
    }

    return QJsonObject{
        {"schemaVersion"_L1, cfg.schemaVersion},
        {"web"_L1, QJsonObject{{"port"_L1, cfg.webPort}}},
        {"sources"_L1, sources},
        {"stations"_L1, stations},
        {"lastKnownInputs"_L1, known},
    };
}

} // namespace adv
