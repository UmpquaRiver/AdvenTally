// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QString>

#include <optional>

namespace adv {

/**
 * One line of the group chat, in the shape v1 remotes understand.
 *
 * Controller (admin) messages target one station or everyone. Sending to
 * several stations creates one message per station, so every remote can
 * acknowledge its own copy.
 */
struct ChatMessage {
    enum class From { Controller, Operator };

    qint64 id = 0;
    QString text;
    From from = From::Controller;
    /** Controller messages: target station number, or nullopt for "all". */
    std::optional<int> target;
    /** Operator messages: the sending station's number. */
    int operatorStation = 0;
    qint64 createdAtMs = 0;
    QList<int> ackedBy; ///< station numbers, controller messages only

    friend bool operator==(const ChatMessage &, const ChatMessage &) = default;
};

inline constexpr int kChatMaxMessages = 100;
inline constexpr int kChatMaxTextLength = 200;

} // namespace adv
