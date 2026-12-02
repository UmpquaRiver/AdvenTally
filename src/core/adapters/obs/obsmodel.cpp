// SPDX-License-Identifier: GPL-3.0-or-later
#include "adapters/obs/obsmodel.h"

#include <QCryptographicHash>
#include <QSet>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace adv::obs {

namespace {

/** Everything visible in `scene`, through nested scenes and groups. */
void collect(const Model &m, const QString &scene, QSet<QString> &visited, QSet<QString> &scenes,
             QSet<QString> &sources)
{
    if (visited.contains(scene))
        return; // OBS forbids cycles, but do not trust that
    visited.insert(scene);
    const auto it = m.items.constFind(scene);
    if (it == m.items.cend())
        return;
    for (const auto &item : *it) {
        if (!item.enabled)
            continue;
        if (item.isGroup) {
            collect(m, item.sourceName, visited, scenes, sources);
        } else if (item.isScene) {
            scenes.insert(item.sourceName);
            collect(m, item.sourceName, visited, scenes, sources);
        } else {
            sources.insert(item.sourceName);
        }
    }
}

void mark(const Model &m, const QString &scene, bool program, SourceTally &t)
{
    if (scene.isEmpty())
        return;
    QSet<QString> visited, scenes, sources;
    scenes.insert(scene);
    collect(m, scene, visited, scenes, sources);
    for (const auto &s : std::as_const(scenes)) {
        auto &f = t.byInput[u"scene:"_s + s];
        (program ? f.program : f.preview) = true;
    }
    for (const auto &s : std::as_const(sources)) {
        auto &f = t.byInput[u"source:"_s + s];
        (program ? f.program : f.preview) = true;
    }
}

} // namespace

QList<SourceInput> inputsFor(const Model &model)
{
    QList<SourceInput> out;
    QSet<QString> groups;
    for (const auto &list : model.items)
        for (const auto &item : list)
            if (item.isGroup)
                groups.insert(item.sourceName);
    for (const auto &scene : model.scenes)
        if (!groups.contains(scene))
            out.append({u"scene:"_s + scene, scene, scene.left(8)});
    QStringList sources;
    for (const auto &list : model.items)
        for (const auto &item : list)
            if (!item.isScene && !item.isGroup && !sources.contains(item.sourceName))
                sources.append(item.sourceName);
    std::sort(sources.begin(), sources.end(), [](const QString &a, const QString &b) {
        return QString::localeAwareCompare(a, b) < 0;
    });
    for (const auto &s : std::as_const(sources))
        out.append({u"source:"_s + s, s, s.left(8)});
    return out;
}

SourceTally tallyFor(const Model &model)
{
    SourceTally t;
    t.inTransition = model.transitioning || !model.fadingOut.isEmpty();
    mark(model, model.preview, false, t);
    mark(model, model.program, true, t);
    if (model.fadingOut != model.program)
        mark(model, model.fadingOut, true, t);
    return t;
}

QString authResponse(const QString &password, const QString &salt, const QString &challenge)
{
    const QByteArray secret =
        QCryptographicHash::hash((password + salt).toUtf8(), QCryptographicHash::Sha256).toBase64();
    return QString::fromLatin1(
        QCryptographicHash::hash(secret + challenge.toUtf8(), QCryptographicHash::Sha256).toBase64());
}

} // namespace adv::obs
