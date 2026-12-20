// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <functional>

// An actual Win32 editor action in the external test plug-in process.
class RackFixtureEditor
{
  public:
    void attach(HWND parent, std::function<void()> callback)
    {
        changed_ = std::move(callback);
        button_ = CreateWindowExW(0, L"BUTTON", L"Set gain to 75%", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 20,
                                  18, 180, 32, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
        SetWindowLongPtrW(button_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        original_ = reinterpret_cast<WNDPROC>(
            SetWindowLongPtrW(button_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&RackFixtureEditor::handle)));
    }
    void detach()
    {
        if (button_ && IsWindow(button_))
            DestroyWindow(button_);
        button_ = nullptr;
        changed_ = {};
    }

  private:
    static LRESULT CALLBACK handle(HWND handle, UINT message, WPARAM w, LPARAM l)
    {
        auto *editor = reinterpret_cast<RackFixtureEditor *>(GetWindowLongPtrW(handle, GWLP_USERDATA));
        if (message == BM_CLICK || message == WM_LBUTTONUP)
        {
            editor->changed_();
            if (message == BM_CLICK)
                return 0;
        }
        return CallWindowProcW(editor->original_, handle, message, w, l);
    }
    HWND button_{};
    WNDPROC original_{};
    std::function<void()> changed_;
};
