// SPDX-License-Identifier: GPL-3.0-or-later
#include "pttkey.h"

#include <QGuiApplication>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcPtt, "adv.ptt")

PttKey::PttKey(QObject *parent) : QObject(parent), m_backend(createBackend(this))
{
    if (qApp != nullptr)
        qApp->installEventFilter(this);
}

PttKey::~PttKey()
{
    if (m_backend)
        m_backend->release();
}

int PttKey::defaultKey()
{
#if defined(Q_OS_MACOS)
    return Qt::Key_F13;
#else
    return Qt::Key_Pause;
#endif
}

bool PttKey::isUsable(int qtKey)
{
    if (qtKey >= Qt::Key_F1 && qtKey <= Qt::Key_F24)
        return true;
    if ((qtKey >= Qt::Key_A && qtKey <= Qt::Key_Z) || (qtKey >= Qt::Key_0 && qtKey <= Qt::Key_9))
        return true;
    switch (qtKey) {
    case Qt::Key_Pause:
    case Qt::Key_ScrollLock:
    case Qt::Key_Insert:
    case Qt::Key_Delete:
    case Qt::Key_Home:
    case Qt::Key_End:
    case Qt::Key_PageUp:
    case Qt::Key_PageDown:
    case Qt::Key_Space:
        return true;
    default:
        return false;
    }
}

QString PttKey::nameOf(int qtKey, int modifiers)
{
    if (qtKey == 0)
        return {};
    return QKeySequence(QKeyCombination(Qt::KeyboardModifiers(modifiers), Qt::Key(qtKey)))
        .toString(QKeySequence::NativeText);
}

bool PttKey::setKey(int qtKey, int modifiers)
{
    if (qtKey != 0 && !isUsable(qtKey))
        return false;
    const auto mods = Qt::KeyboardModifiers(modifiers)
        & (Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier | Qt::MetaModifier);
    setDown(false);
    if (m_backend)
        m_backend->release();
    m_key = qtKey;
    m_modifiers = mods;
    m_global = qtKey != 0 && m_backend && m_backend->grab(qtKey, mods);
    qCInfo(lcPtt) << "push-to-talk key" << keyName() << (m_global ? "(system-wide)" : "(in the app only)");
    emit keyChanged();
    return true;
}

void PttKey::setSuspended(bool suspended)
{
    if (suspended == m_suspended)
        return;
    setDown(false);
    m_suspended = suspended;
    emit suspendedChanged();
}

void PttKey::setDown(bool down)
{
    if (m_suspended || down == m_down)
        return;
    m_down = down;
    emit downChanged();
    if (down)
        emit pressed();
    else
        emit released();
}

bool PttKey::eventFilter(QObject *watched, QEvent *event)
{
    if (m_key != 0 && (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease)) {
        // Only the event sent to a window: Qt delivers each key to several objects.
        if (!watched->isWindowType())
            return false;
        auto *e = static_cast<QKeyEvent *>(event);
        if (e->key() != m_key)
            return false;
        if (event->type() == QEvent::KeyPress) {
            const auto mods = e->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier | Qt::MetaModifier);
            if (mods != m_modifiers)
                return false;
            if (!e->isAutoRepeat())
                setDown(true);
            return !m_suspended;
        }
        if (!e->isAutoRepeat())
            setDown(false);
        return !m_suspended;
    }
    return QObject::eventFilter(watched, event);
}

#if !defined(Q_OS_WIN) && !defined(Q_OS_MACOS) && !defined(ADVENTALLY_HAVE_XCB)
std::unique_ptr<PttKey::Backend> PttKey::createBackend(PttKey *)
{
    return nullptr; // in the app only
}
#endif
