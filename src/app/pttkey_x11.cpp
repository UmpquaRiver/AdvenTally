// SPDX-License-Identifier: GPL-3.0-or-later
//
// Push-to-talk key on X11: a passive grab on the root window, so the key
// reaches AdvenTally whichever window has focus. Not used on Wayland (no
// root window; the key then works inside the app only).
#include "pttkey.h"

#include <QAbstractNativeEventFilter>
#include <QGuiApplication>
#include <QtGui/qguiapplication_platform.h>
#include <QLoggingCategory>

#include <xcb/xcb.h>

#include <cstdlib>
#include <vector>

Q_DECLARE_LOGGING_CATEGORY(lcPtt)

namespace {

xcb_keysym_t keysymFor(int qtKey)
{
    if (qtKey >= Qt::Key_F1 && qtKey <= Qt::Key_F24)
        return 0xffbe + static_cast<xcb_keysym_t>(qtKey - Qt::Key_F1); // XK_F1..XK_F24
    if (qtKey >= Qt::Key_A && qtKey <= Qt::Key_Z)
        return 'a' + static_cast<xcb_keysym_t>(qtKey - Qt::Key_A);
    if (qtKey >= Qt::Key_0 && qtKey <= Qt::Key_9)
        return '0' + static_cast<xcb_keysym_t>(qtKey - Qt::Key_0);
    switch (qtKey) {
    case Qt::Key_Pause: return 0xff13;
    case Qt::Key_ScrollLock: return 0xff14;
    case Qt::Key_Insert: return 0xff63;
    case Qt::Key_Delete: return 0xffff;
    case Qt::Key_Home: return 0xff50;
    case Qt::Key_End: return 0xff57;
    case Qt::Key_PageUp: return 0xff55;
    case Qt::Key_PageDown: return 0xff56;
    case Qt::Key_Space: return 0x20;
    default: return 0;
    }
}

class X11Backend final : public PttKey::Backend, public QAbstractNativeEventFilter {
public:
    X11Backend(PttKey *owner, xcb_connection_t *connection) : m_owner(owner), m_conn(connection)
    {
        m_root = xcb_setup_roots_iterator(xcb_get_setup(m_conn)).data->root;
        m_releaseTimer.setSingleShot(true);
        m_releaseTimer.setInterval(40);
        QObject::connect(&m_releaseTimer, &QTimer::timeout, owner, [this] { m_owner->setDown(false); });
        qGuiApp->installNativeEventFilter(this);
    }
    ~X11Backend() override
    {
        if (qGuiApp != nullptr)
            qGuiApp->removeNativeEventFilter(this);
        release();
    }

    bool grab(int qtKey, Qt::KeyboardModifiers modifiers) override
    {
        release();
        const xcb_keysym_t sym = keysymFor(qtKey);
        m_keycodes = keycodesFor(sym);
        if (m_keycodes.empty())
            return false;
        m_mods = 0;
        if (modifiers & Qt::ShiftModifier) m_mods |= XCB_MOD_MASK_SHIFT;
        if (modifiers & Qt::ControlModifier) m_mods |= XCB_MOD_MASK_CONTROL;
        if (modifiers & Qt::AltModifier) m_mods |= XCB_MOD_MASK_1;
        if (modifiers & Qt::MetaModifier) m_mods |= XCB_MOD_MASK_4;

        bool ok = true;
        for (const xcb_keycode_t code : m_keycodes) {
            // Also with Caps Lock and Num Lock on.
            for (const uint16_t extra : {uint16_t(0), uint16_t(XCB_MOD_MASK_LOCK), uint16_t(XCB_MOD_MASK_2),
                                         uint16_t(XCB_MOD_MASK_LOCK | XCB_MOD_MASK_2)}) {
                const auto cookie = xcb_grab_key_checked(m_conn, 1, m_root, static_cast<uint16_t>(m_mods | extra),
                                                         code, XCB_GRAB_MODE_ASYNC, XCB_GRAB_MODE_ASYNC);
                if (xcb_generic_error_t *err = xcb_request_check(m_conn, cookie)) {
                    ok = false; // BadAccess: another program holds this key
                    std::free(err);
                }
            }
        }
        if (!ok) {
            qCWarning(lcPtt) << "another program already uses this key system-wide";
            release();
        }
        return ok;
    }

    void release() override
    {
        for (const xcb_keycode_t code : m_keycodes)
            xcb_ungrab_key(m_conn, code, m_root, XCB_MOD_MASK_ANY);
        if (!m_keycodes.empty())
            xcb_flush(m_conn);
        m_keycodes.clear();
        m_releaseTimer.stop();
    }

    bool nativeEventFilter(const QByteArray &eventType, void *message, qintptr *) override
    {
        if (m_keycodes.empty() || eventType != "xcb_generic_event_t")
            return false;
        const auto *ev = static_cast<const xcb_generic_event_t *>(message);
        const auto type = ev->response_type & ~0x80;
        if (type != XCB_KEY_PRESS && type != XCB_KEY_RELEASE)
            return false;
        const auto *key = static_cast<const xcb_key_press_event_t *>(message);
        if (key->event != m_root || !isOurs(key->detail))
            return false;
        if (type == XCB_KEY_PRESS) {
            // An auto-repeat arrives as release + press: the press cancels the release.
            m_releaseTimer.stop();
            m_owner->setDown(true);
        } else {
            m_releaseTimer.start();
        }
        return true;
    }

private:
    bool isOurs(xcb_keycode_t code) const
    {
        for (const xcb_keycode_t c : m_keycodes)
            if (c == code)
                return true;
        return false;
    }

    std::vector<xcb_keycode_t> keycodesFor(xcb_keysym_t sym) const
    {
        std::vector<xcb_keycode_t> out;
        if (sym == 0)
            return out;
        const xcb_setup_t *setup = xcb_get_setup(m_conn);
        const auto first = setup->min_keycode;
        const auto count = static_cast<uint8_t>(setup->max_keycode - first + 1);
        auto *reply = xcb_get_keyboard_mapping_reply(m_conn, xcb_get_keyboard_mapping(m_conn, first, count), nullptr);
        if (reply == nullptr)
            return out;
        const xcb_keysym_t *syms = xcb_get_keyboard_mapping_keysyms(reply);
        const int perCode = reply->keysyms_per_keycode;
        for (int i = 0; i < count; ++i) {
            for (int j = 0; j < perCode; ++j) {
                if (syms[i * perCode + j] == sym) {
                    out.push_back(static_cast<xcb_keycode_t>(first + i));
                    break;
                }
            }
        }
        std::free(reply);
        return out;
    }

    PttKey *m_owner;
    xcb_connection_t *m_conn;
    xcb_window_t m_root = 0;
    std::vector<xcb_keycode_t> m_keycodes;
    uint16_t m_mods = 0;
    QTimer m_releaseTimer;
};

} // namespace

std::unique_ptr<PttKey::Backend> PttKey::createBackend(PttKey *owner)
{
    auto *x11 = qGuiApp ? qGuiApp->nativeInterface<QNativeInterface::QX11Application>() : nullptr;
    if (x11 == nullptr || x11->connection() == nullptr)
        return nullptr; // Wayland, offscreen: in the app only
    return std::make_unique<X11Backend>(owner, x11->connection());
}
