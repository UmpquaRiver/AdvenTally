// SPDX-License-Identifier: GPL-3.0-or-later
//
// Push-to-talk key on Windows: a low-level keyboard hook sees the key go
// down and up whichever app is in front (RegisterHotKey reports no release).
// The hook runs on the GUI thread's message loop and does very little.
#include "pttkey.h"

#include <QLoggingCategory>

#include <qt_windows.h>

Q_DECLARE_LOGGING_CATEGORY(lcPtt)

namespace {

UINT vkFor(int qtKey)
{
    if (qtKey >= Qt::Key_F1 && qtKey <= Qt::Key_F24)
        return VK_F1 + static_cast<UINT>(qtKey - Qt::Key_F1);
    if (qtKey >= Qt::Key_A && qtKey <= Qt::Key_Z)
        return 'A' + static_cast<UINT>(qtKey - Qt::Key_A);
    if (qtKey >= Qt::Key_0 && qtKey <= Qt::Key_9)
        return '0' + static_cast<UINT>(qtKey - Qt::Key_0);
    switch (qtKey) {
    case Qt::Key_Pause: return VK_PAUSE;
    case Qt::Key_ScrollLock: return VK_SCROLL;
    case Qt::Key_Insert: return VK_INSERT;
    case Qt::Key_Delete: return VK_DELETE;
    case Qt::Key_Home: return VK_HOME;
    case Qt::Key_End: return VK_END;
    case Qt::Key_PageUp: return VK_PRIOR;
    case Qt::Key_PageDown: return VK_NEXT;
    case Qt::Key_Space: return VK_SPACE;
    default: return 0;
    }
}

class WinBackend;
WinBackend *g_backend = nullptr; // one PttKey per process

bool isDown(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

class WinBackend final : public PttKey::Backend {
public:
    explicit WinBackend(PttKey *owner) : m_owner(owner) { g_backend = this; }
    ~WinBackend() override
    {
        release();
        g_backend = nullptr;
    }

    bool grab(int qtKey, Qt::KeyboardModifiers modifiers) override
    {
        release();
        m_vk = vkFor(qtKey);
        if (m_vk == 0)
            return false;
        m_modifiers = modifiers;
        m_hook = SetWindowsHookExW(WH_KEYBOARD_LL, &WinBackend::hookProc, GetModuleHandleW(nullptr), 0);
        if (m_hook == nullptr) {
            qCWarning(lcPtt) << "keyboard hook failed:" << GetLastError();
            return false;
        }
        return true;
    }

    void release() override
    {
        if (m_hook != nullptr) {
            UnhookWindowsHookEx(m_hook);
            m_hook = nullptr;
        }
    }

private:
    bool modifiersMatch() const
    {
        return isDown(VK_CONTROL) == m_modifiers.testFlag(Qt::ControlModifier)
            && isDown(VK_MENU) == m_modifiers.testFlag(Qt::AltModifier)
            && isDown(VK_SHIFT) == m_modifiers.testFlag(Qt::ShiftModifier)
            && (isDown(VK_LWIN) || isDown(VK_RWIN)) == m_modifiers.testFlag(Qt::MetaModifier);
    }

    static LRESULT CALLBACK hookProc(int code, WPARAM wParam, LPARAM lParam)
    {
        if (code == HC_ACTION && g_backend != nullptr) {
            const auto *info = reinterpret_cast<const KBDLLHOOKSTRUCT *>(lParam);
            if (info->vkCode == g_backend->m_vk) {
                const bool down = wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN;
                if (down) {
                    if (g_backend->modifiersMatch())
                        g_backend->m_owner->setDown(true); // repeats change nothing
                } else {
                    g_backend->m_owner->setDown(false);
                }
            }
        }
        return CallNextHookEx(nullptr, code, wParam, lParam);
    }

    PttKey *m_owner;
    HHOOK m_hook = nullptr;
    UINT m_vk = 0;
    Qt::KeyboardModifiers m_modifiers;
};

} // namespace

std::unique_ptr<PttKey::Backend> PttKey::createBackend(PttKey *owner)
{
    return std::make_unique<WinBackend>(owner);
}
