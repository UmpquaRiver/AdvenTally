// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QTimer>

#include <memory>

/**
 * The push-to-talk key: one key (with optional Ctrl/Alt/Shift/Meta) that
 * reports when it goes down and up, also while another app is in front
 * where the system allows it:
 *   Windows        low-level keyboard hook
 *   macOS          Carbon hot key (no Accessibility permission needed)
 *   Linux X11      key grab on the root window
 *   Linux Wayland  only while AdvenTally has focus (no global shortcuts API
 *                  that reports key release)
 * Inside the app the key always works, through an application event filter.
 *
 * Keys are stored as Qt::Key values; each backend maps the ones it supports
 * (F1-F24, Pause, Scroll Lock, Insert, Delete, Home, End, Page Up/Down,
 * Space, A-Z, 0-9).
 */
class PttKey : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(PttKey)
    QML_UNCREATABLE("Owned by Desktop")
    Q_PROPERTY(int key READ key NOTIFY keyChanged)
    Q_PROPERTY(int modifiers READ modifiers NOTIFY keyChanged)
    Q_PROPERTY(QString keyName READ keyName NOTIFY keyChanged)
    /** True when the key also works while another app is in front. */
    Q_PROPERTY(bool global READ global NOTIFY keyChanged)
    Q_PROPERTY(bool down READ down NOTIFY downChanged)
    /** While true (choosing a new key in Settings) the key does nothing. */
    Q_PROPERTY(bool suspended READ suspended WRITE setSuspended NOTIFY suspendedChanged)

public:
    class Backend {
    public:
        virtual ~Backend() = default;
        /** Start reporting this key system-wide. @return false if not possible. */
        virtual bool grab(int qtKey, Qt::KeyboardModifiers modifiers) = 0;
        virtual void release() = 0;
    };

    explicit PttKey(QObject *parent = nullptr);
    ~PttKey() override;

    [[nodiscard]] int key() const { return m_key; }
    [[nodiscard]] int modifiers() const { return static_cast<int>(m_modifiers.toInt()); }
    [[nodiscard]] QString keyName() const { return nameOf(m_key, static_cast<int>(m_modifiers.toInt())); }
    [[nodiscard]] bool global() const { return m_global; }
    [[nodiscard]] bool down() const { return m_down; }
    [[nodiscard]] bool suspended() const { return m_suspended; }
    void setSuspended(bool suspended);

    /** Use this key (0: none). Returns false for a key that cannot be used. */
    Q_INVOKABLE bool setKey(int qtKey, int modifiers);
    Q_INVOKABLE static bool isUsable(int qtKey);
    Q_INVOKABLE static QString nameOf(int qtKey, int modifiers);
    /** Pause, or F13 on macOS (Mac keyboards have no Pause key). */
    Q_INVOKABLE static int defaultKey();

    /** Backends: the key went down or up (repeats are ignored). */
    void setDown(bool down);

signals:
    void keyChanged();
    void downChanged();
    void suspendedChanged();
    void pressed();
    void released();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    static std::unique_ptr<Backend> createBackend(PttKey *owner);

    std::unique_ptr<Backend> m_backend;
    int m_key = 0;
    Qt::KeyboardModifiers m_modifiers;
    bool m_global = false;
    bool m_down = false;
    bool m_suspended = false;
};
