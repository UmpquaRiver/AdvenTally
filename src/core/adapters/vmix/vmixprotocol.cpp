// SPDX-License-Identifier: GPL-3.0-or-later
#include "adapters/vmix/vmixprotocol.h"

#include <QXmlStreamReader>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

namespace adv::vmix {

QList<Message> StreamParser::feed(QByteArrayView data)
{
    QList<Message> out;
    if (m_failed)
        return out;
    m_buffer.append(data);
    qsizetype pos = 0;
    while (pos < m_buffer.size()) {
        if (m_xmlRemaining >= 0) {
            if (m_buffer.size() - pos < m_xmlRemaining)
                break;
            m_xml.detail = m_buffer.mid(pos, m_xmlRemaining);
            pos += m_xmlRemaining;
            m_xmlRemaining = -1;
            out.append(std::exchange(m_xml, {}));
            continue;
        }
        const qsizetype nl = m_buffer.indexOf('\n', pos);
        if (nl < 0) {
            if (m_buffer.size() - pos > kMaxLine)
                m_failed = true;
            break;
        }
        QByteArray line = m_buffer.mid(pos, nl - pos);
        pos = nl + 1;
        if (line.endsWith('\r'))
            line.chop(1);
        if (line.trimmed().isEmpty())
            continue;
        Message m;
        const qsizetype sp1 = line.indexOf(' ');
        m.command = QString::fromLatin1(line.left(sp1 < 0 ? line.size() : sp1));
        if (sp1 >= 0) {
            const qsizetype sp2 = line.indexOf(' ', sp1 + 1);
            m.status = QString::fromLatin1(line.mid(sp1 + 1, sp2 < 0 ? -1 : sp2 - sp1 - 1));
            if (sp2 >= 0)
                m.detail = line.mid(sp2 + 1);
        }
        if (m.command == "XML"_L1) {
            bool ok = false;
            const qlonglong size = m.status.toLongLong(&ok);
            if (ok) {
                if (size < 0 || size > kMaxXml) {
                    m_failed = true;
                    break;
                }
                m_xmlRemaining = static_cast<qsizetype>(size);
                m_xml = m; // emitted once its payload is complete
                continue;
            }
        }
        out.append(m);
    }
    m_buffer.remove(0, pos);
    if (m_failed)
        m_buffer.clear();
    return out;
}

QList<int> parseTally(QByteArrayView digits)
{
    QList<int> out;
    out.reserve(digits.size());
    for (const char c : digits) {
        if (c == '\r' || c == '\n' || c == ' ')
            break;
        out.append(c == '1' ? 1 : c == '2' ? 2 : 0);
    }
    return out;
}

std::optional<State> parseXml(QByteArrayView xml)
{
    State state;
    QXmlStreamReader r(xml);
    QList<QString> names;
    while (!r.atEnd()) {
        switch (r.readNext()) {
        case QXmlStreamReader::StartElement: {
            names.append(r.name().toString());
            const QString &name = names.last();
            const int depth = int(names.size());
            if (depth == 3 && name == "input"_L1 && names[1] == "inputs"_L1) {
                const auto attrs = r.attributes();
                Input in;
                in.number = attrs.value("number"_L1).toInt();
                in.key = attrs.value("key"_L1).toString();
                in.title = attrs.value("title"_L1).toString().trimmed();
                in.shortTitle = attrs.value("shortTitle"_L1).toString().trimmed();
                if (in.number > 0)
                    state.inputs.append(in);
            } else if (depth == 2) {
                const auto readInt = [&r] { return r.readElementText(QXmlStreamReader::SkipChildElements).trimmed().toInt(); };
                if (name == "version"_L1) {
                    state.version = r.readElementText(QXmlStreamReader::SkipChildElements).trimmed();
                    names.removeLast();
                } else if (name == "edition"_L1) {
                    state.edition = r.readElementText(QXmlStreamReader::SkipChildElements).trimmed();
                    names.removeLast();
                } else if (name == "active"_L1) {
                    state.active = readInt();
                    names.removeLast();
                } else if (name == "preview"_L1) {
                    state.preview = readInt();
                    names.removeLast();
                }
            }
            break;
        }
        case QXmlStreamReader::EndElement:
            if (!names.isEmpty())
                names.removeLast();
            break;
        default:
            break;
        }
    }
    if (r.hasError())
        return std::nullopt;
    return state;
}

QByteArray encodeTally(const QList<int> &states)
{
    QByteArray out;
    out.reserve(states.size());
    for (const int s : states)
        out.append(static_cast<char>('0' + std::clamp(s, 0, 2)));
    return out;
}

} // namespace adv::vmix
