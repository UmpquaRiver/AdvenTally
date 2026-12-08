// SPDX-License-Identifier: GPL-3.0-or-later
//
// Push-to-talk key on macOS: a Carbon hot key. It reports press and
// release whichever app is in front and, unlike an event tap, needs no
// Accessibility permission.
#include "pttkey.h"

#include <QLoggingCategory>

#include <Carbon/Carbon.h>

Q_DECLARE_LOGGING_CATEGORY(lcPtt)

namespace {

int kvkFor(int qtKey)
{
    static const int fKeys[] = {kVK_F1, kVK_F2, kVK_F3, kVK_F4, kVK_F5, kVK_F6, kVK_F7,
                                kVK_F8, kVK_F9, kVK_F10, kVK_F11, kVK_F12, kVK_F13, kVK_F14,
                                kVK_F15, kVK_F16, kVK_F17, kVK_F18, kVK_F19, kVK_F20};
    if (qtKey >= Qt::Key_F1 && qtKey <= Qt::Key_F20)
        return fKeys[qtKey - Qt::Key_F1];
    static const int letters[] = {kVK_ANSI_A, kVK_ANSI_B, kVK_ANSI_C, kVK_ANSI_D, kVK_ANSI_E, kVK_ANSI_F,
                                  kVK_ANSI_G, kVK_ANSI_H, kVK_ANSI_I, kVK_ANSI_J, kVK_ANSI_K, kVK_ANSI_L,
                                  kVK_ANSI_M, kVK_ANSI_N, kVK_ANSI_O, kVK_ANSI_P, kVK_ANSI_Q, kVK_ANSI_R,
                                  kVK_ANSI_S, kVK_ANSI_T, kVK_ANSI_U, kVK_ANSI_V, kVK_ANSI_W, kVK_ANSI_X,
                                  kVK_ANSI_Y, kVK_ANSI_Z};
    if (qtKey >= Qt::Key_A && qtKey <= Qt::Key_Z)
        return letters[qtKey - Qt::Key_A];
    static const int digits[] = {kVK_ANSI_0, kVK_ANSI_1, kVK_ANSI_2, kVK_ANSI_3, kVK_ANSI_4,
                                 kVK_ANSI_5, kVK_ANSI_6, kVK_ANSI_7, kVK_ANSI_8, kVK_ANSI_9};
    if (qtKey >= Qt::Key_0 && qtKey <= Qt::Key_9)
        return digits[qtKey - Qt::Key_0];
    switch (qtKey) {
    case Qt::Key_Insert: return kVK_Help; // the Insert position on Mac extended keyboards
    case Qt::Key_Delete: return kVK_ForwardDelete;
    case Qt::Key_Home: return kVK_Home;
    case Qt::Key_End: return kVK_End;
    case Qt::Key_PageUp: return kVK_PageUp;
    case Qt::Key_PageDown: return kVK_PageDown;
    case Qt::Key_Space: return kVK_Space;
    default: return -1; // Pause and Scroll Lock do not exist on a Mac
    }
}

class MacBackend final : public PttKey::Backend {
public:
    explicit MacBackend(PttKey *owner) : m_owner(owner)
    {
        const EventTypeSpec types[] = {{kEventClassKeyboard, kEventHotKeyPressed},
                                       {kEventClassKeyboard, kEventHotKeyReleased}};
        InstallApplicationEventHandler(&MacBackend::handler, 2, types, this, &m_handler);
    }
    ~MacBackend() override
    {
        release();
        if (m_handler != nullptr)
            RemoveEventHandler(m_handler);
    }

    bool grab(int qtKey, Qt::KeyboardModifiers modifiers) override
    {
        release();
        const int code = kvkFor(qtKey);
        if (code < 0)
            return false;
        // Qt swaps Control and Command on macOS: Qt::ControlModifier is ⌘.
        UInt32 mods = 0;
        if (modifiers & Qt::ControlModifier) mods |= cmdKey;
        if (modifiers & Qt::MetaModifier) mods |= controlKey;
        if (modifiers & Qt::AltModifier) mods |= optionKey;
        if (modifiers & Qt::ShiftModifier) mods |= shiftKey;
        const EventHotKeyID id = {0x41445654, 1}; // 'ADVT'
        const OSStatus status = RegisterEventHotKey(static_cast<UInt32>(code), mods, id,
                                                    GetApplicationEventTarget(), 0, &m_hotKey);
        if (status != noErr) {
            qCWarning(lcPtt) << "RegisterEventHotKey failed:" << status;
            m_hotKey = nullptr;
            return false;
        }
        return true;
    }

    void release() override
    {
        if (m_hotKey != nullptr) {
            UnregisterEventHotKey(m_hotKey);
            m_hotKey = nullptr;
        }
    }

private:
    static OSStatus handler(EventHandlerCallRef, EventRef event, void *userData)
    {
        auto *self = static_cast<MacBackend *>(userData);
        self->m_owner->setDown(GetEventKind(event) == kEventHotKeyPressed);
        return noErr;
    }

    PttKey *m_owner;
    EventHandlerRef m_handler = nullptr;
    EventHotKeyRef m_hotKey = nullptr;
};

} // namespace

std::unique_ptr<PttKey::Backend> PttKey::createBackend(PttKey *owner)
{
    return std::make_unique<MacBackend>(owner);
}
