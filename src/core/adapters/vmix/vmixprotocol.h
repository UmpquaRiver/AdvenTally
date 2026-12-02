// SPDX-License-Identifier: GPL-3.0-or-later
//
// vMix TCP API (port 8099): line-based, "COMMAND STATUS DETAILS\r\n".
//
//   SUBSCRIBE TALLY  -> "SUBSCRIBE OK TALLY", then "TALLY OK 0121..." on change
//   TALLY            -> "TALLY OK 0121..." (one digit per input, numbered
//                       from 1: 0 off, 1 program, 2 preview)
//   XML              -> "XML <bytes>\r\n" followed by that many bytes of XML
//   VERSION          -> "VERSION OK 27.0.0.49"
//
// No I/O here, so it can be unit-tested and fuzzed.
#pragma once

#include <QByteArray>
#include <QByteArrayView>
#include <QList>
#include <QString>

#include <optional>

namespace adv::vmix {

inline constexpr quint16 kDefaultPort = 8099;
inline constexpr qsizetype kMaxLine = 64 * 1024;
inline constexpr qsizetype kMaxXml = 32 * 1024 * 1024;

struct Message {
    QString command; ///< "TALLY", "XML", "VERSION", ...
    QString status;  ///< "OK", "ER", or the byte count for XML
    QByteArray detail; ///< rest of the line; for XML the document
};

/** Splits the byte stream into messages, including XML payloads. */
class StreamParser {
public:
    QList<Message> feed(QByteArrayView data);
    /** A line or payload exceeded the limits; the connection is unusable. */
    [[nodiscard]] bool failed() const { return m_failed; }

private:
    QByteArray m_buffer;
    Message m_xml;                 ///< the XML reply whose payload is being read
    qsizetype m_xmlRemaining = -1; ///< >= 0 while reading an XML payload
    bool m_failed = false;
};

/** Tally digits as 0/1/2 per input (index 0 = input 1); others become 0. */
[[nodiscard]] QList<int> parseTally(QByteArrayView digits);

struct Input {
    int number = 0;
    QString key;   ///< vMix's GUID, stable across reordering
    QString title;
    QString shortTitle;
    friend bool operator==(const Input &, const Input &) = default;
};

struct State {
    QString version;
    QString edition;
    QList<Input> inputs; ///< in vMix order
    int active = 0;      ///< program input number
    int preview = 0;
};

/** The parts of vMix's XML state AdvenTally needs; nullopt if malformed. */
[[nodiscard]] std::optional<State> parseXml(QByteArrayView xml);

[[nodiscard]] QByteArray encodeTally(const QList<int> &states);

} // namespace adv::vmix
