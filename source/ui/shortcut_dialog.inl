// Included inside EmberGenMenuControls; state belongs only to our modal dialog.
inline WORD pendingShortcut = VK_F3;
inline bool listening = false;
inline UINT heldCaptureKey = 0;
inline HWND hoveredButton = nullptr;
inline HBRUSH dialogBrush = nullptr;
inline HFONT dialogFont = nullptr;

inline void layoutDialog(HWND dialog) {
    HDC dc = GetDC(dialog);
    const auto oldFont = SelectObject(dc, dialogFont);
    TEXTMETRICW metrics{}; GetTextMetricsW(dc, &metrics);
    const int line = metrics.tmHeight;
    const int margin = (std::max)(8, line), gap = (std::max)(4, line / 2);
    SIZE hint{};
    constexpr wchar_t reference[] = L"按 Esc 取消录入，点击“确定”保存。";
    GetTextExtentPoint32W(dc, reference, static_cast<int>(wcslen(reference)), &hint);
    const int width = (hint.cx + line) * 130 / 100;
    const int buttonHeight = line + gap * 2;
    int y = margin;
    auto placeText = [&](int id) {
        wchar_t text[256]{}; GetDlgItemTextW(dialog, id, text, 256);
        RECT box{0, 0, width, 0};
        DrawTextW(dc, text, -1, &box, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
        const int height = (std::max)(line, static_cast<int>(box.bottom));
        MoveWindow(GetDlgItem(dialog, id), margin, y, width, height, TRUE);
        y += height + gap;
    };
    placeText(205);
    MoveWindow(GetDlgItem(dialog, 202), margin, y, width, buttonHeight, TRUE);
    y += buttonHeight + gap;
    placeText(206); placeText(207);
    const bool error = GetWindowTextLengthW(GetDlgItem(dialog, 204)) != 0;
    ShowWindow(GetDlgItem(dialog, 204), error ? SW_SHOW : SW_HIDE);
    if (error) placeText(204);
    const int buttonWidth = line * 4;
    MoveWindow(GetDlgItem(dialog, 203), margin, y, buttonWidth, buttonHeight, TRUE);
    MoveWindow(GetDlgItem(dialog, IDCANCEL), margin + width - buttonWidth * 2 - gap, y, buttonWidth, buttonHeight, TRUE);
    MoveWindow(GetDlgItem(dialog, IDOK), margin + width - buttonWidth, y, buttonWidth, buttonHeight, TRUE);
    RECT client{}, window{}; GetClientRect(dialog, &client); GetWindowRect(dialog, &window);
    SetWindowPos(dialog, nullptr, 0, 0, width + margin * 2 + (window.right-window.left-client.right),
        y + buttonHeight + margin + (window.bottom-window.top-client.bottom), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    SelectObject(dc, oldFont); ReleaseDC(dialog, dc);
    InvalidateRect(dialog, nullptr, TRUE);
}

inline void setDialogError(HWND dialog, const wchar_t* text) {
    SetDlgItemTextW(dialog, 204, text);
    layoutDialog(dialog);
}

inline std::wstring keyLabel(WORD value) {
    std::wstring text;
    const BYTE modifiers = HIBYTE(value);
    if (modifiers & HOTKEYF_CONTROL) text += L"Ctrl + ";
    if (modifiers & HOTKEYF_SHIFT) text += L"Shift + ";
    if (modifiers & HOTKEYF_ALT) text += L"Alt + ";
    UINT scan = MapVirtualKeyW(LOBYTE(value), MAPVK_VK_TO_VSC);
    if (modifiers & HOTKEYF_EXT) scan |= 0x100;
    wchar_t name[80]{};
    if (GetKeyNameTextW(static_cast<LONG>(scan << 16), name, 80)) text += name;
    else text += L"VK " + std::to_wstring(LOBYTE(value));
    return text;
}

inline void refreshCapture(HWND dialog) {
    const auto text = listening ? std::wstring(L"等待按键…") : L"当前：" + keyLabel(pendingShortcut);
    SetDlgItemTextW(dialog, 202, text.c_str());
    EnableWindow(GetDlgItem(dialog, IDOK), !listening);
    InvalidateRect(GetDlgItem(dialog, 202), nullptr, FALSE);
}

inline void captureKey(HWND dialog, UINT key, LPARAM flags, BYTE modifiers) {
    if (heldCaptureKey || (flags & (1LL << 30))) return;
    if (!listening) return;
    if (key == VK_SHIFT || key == VK_CONTROL || key == VK_MENU) return;
    heldCaptureKey = key;
    if (key == VK_ESCAPE) { listening = false; refreshCapture(dialog); return; }
    if (key == VK_LWIN || key == VK_RWIN || (GetKeyState(VK_LWIN) & 0x8000) ||
        (GetKeyState(VK_RWIN) & 0x8000)) {
        setDialogError(dialog, L"不支持 Windows 系统组合键，请重新录入。"); return;
    }
    if (flags & (1LL << 24)) modifiers |= HOTKEYF_EXT;
    pendingShortcut = MAKEWORD(static_cast<BYTE>(key), modifiers);
    listening = false;
    setDialogError(dialog, L"");
    refreshCapture(dialog);
}

inline LRESULT CALLBACK dialogButtonProc(HWND buttonWindow, UINT message, WPARAM wParam,
                                         LPARAM lParam, UINT_PTR, DWORD_PTR) {
    const HWND dialog = GetParent(buttonWindow);
    const bool capture = GetDlgCtrlID(buttonWindow) == 202;
    if (message == WM_MOUSEMOVE && hoveredButton != buttonWindow) {
        hoveredButton = buttonWindow;
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, buttonWindow, 0}; TrackMouseEvent(&track);
        InvalidateRect(buttonWindow, nullptr, FALSE);
    }
    if (message == WM_MOUSELEAVE && hoveredButton == buttonWindow) {
        hoveredButton = nullptr; InvalidateRect(buttonWindow, nullptr, FALSE);
    }
    if (message == WM_SETCURSOR) {
        SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(32649))); return TRUE;
    }
    if (capture && (listening || heldCaptureKey)) {
        if (message == WM_GETDLGCODE) return DLGC_WANTALLKEYS;
        if (message == WM_KEYDOWN || message == WM_SYSKEYDOWN) {
            BYTE modifiers = 0;
            if (GetKeyState(VK_CONTROL) & 0x8000) modifiers |= HOTKEYF_CONTROL;
            if (GetKeyState(VK_SHIFT) & 0x8000) modifiers |= HOTKEYF_SHIFT;
            if (GetKeyState(VK_MENU) & 0x8000) modifiers |= HOTKEYF_ALT;
            captureKey(dialog, static_cast<UINT>(wParam), lParam, modifiers); return 0;
        }
        if (message == WM_KEYUP || message == WM_SYSKEYUP) {
            if (heldCaptureKey == wParam) heldCaptureKey = 0;
            return 0;
        }
        if (message == WM_CHAR || message == WM_SYSCHAR) return 0;
    }
    if (message == WM_NCDESTROY) RemoveWindowSubclass(buttonWindow, dialogButtonProc, 1);
    return DefSubclassProc(buttonWindow, message, wParam, lParam);
}

inline INT_PTR CALLBACK dialogProc(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_INITDIALOG) {
        pendingShortcut = shortcut; listening = false; heldCaptureKey = 0; hoveredButton = nullptr;
        dialogBrush = CreateSolidBrush(RGB(48, 48, 48));
        const UINT dpi = GetDpiForWindow(dialog);
        dialogFont = CreateFontW(-MulDiv(9, static_cast<int>(dpi ? dpi : 96), 72),
            0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
        SendMessageW(dialog, WM_SETFONT, reinterpret_cast<WPARAM>(dialogFont), FALSE);
        for (int id : {202, 203, 204, 205, 206, 207, IDOK, IDCANCEL})
            SendDlgItemMessageW(dialog, id, WM_SETFONT, reinterpret_cast<WPARAM>(dialogFont), FALSE);
        const BOOL dark = TRUE;
        DwmSetWindowAttribute(dialog, 20, &dark, sizeof(dark));
        for (int id : {202, 203, IDOK, IDCANCEL})
            SetWindowSubclass(GetDlgItem(dialog, id), dialogButtonProc, 1, 0);
        refreshCapture(dialog);
        layoutDialog(dialog);
        RECT ownerRect{}, dialogRect{};
        GetWindowRect(GetParent(dialog), &ownerRect); GetWindowRect(dialog, &dialogRect);
        SetWindowPos(dialog, nullptr, ownerRect.left + (ownerRect.right-ownerRect.left-dialogRect.right+dialogRect.left)/2,
            ownerRect.top + (ownerRect.bottom-ownerRect.top-dialogRect.bottom+dialogRect.top)/2,
            0, 0, SWP_NOSIZE | SWP_NOZORDER);
        SetFocus(GetDlgItem(dialog, IDOK));
        return FALSE;
    }
    if (message == WM_CTLCOLORDLG || message == WM_CTLCOLORSTATIC) {
        const HDC dc = reinterpret_cast<HDC>(wParam);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, GetDlgCtrlID(reinterpret_cast<HWND>(lParam)) == 204 ? RGB(255,180,168) : RGB(215,215,215));
        return reinterpret_cast<INT_PTR>(dialogBrush);
    }
    if (message == WM_DRAWITEM) {
        const auto* item = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
        if (item->CtlType != ODT_BUTTON) return FALSE;
        const bool disabled = (item->itemState & ODS_DISABLED) != 0;
        const bool active = item->CtlID == 202 && listening;
        const bool hot = hoveredButton == item->hwndItem;
        FillRect(item->hDC, &item->rcItem, dialogBrush);
        HBRUSH fill = CreateSolidBrush((item->itemState & ODS_SELECTED) ? RGB(51,51,51) :
            hot ? RGB(76,76,76) : RGB(63,63,63));
        HPEN pen = CreatePen(PS_SOLID, 1, active || item->CtlID == IDOK ||
            (item->itemState & ODS_FOCUS) ? RGB(102,170,255) : RGB(86,86,86));
        auto oldBrush = SelectObject(item->hDC, fill); auto oldPen = SelectObject(item->hDC, pen);
        RoundRect(item->hDC, item->rcItem.left, item->rcItem.top, item->rcItem.right, item->rcItem.bottom, 6, 6);
        SelectObject(item->hDC, oldBrush); SelectObject(item->hDC, oldPen); DeleteObject(fill); DeleteObject(pen);
        const auto oldFont = SelectObject(item->hDC, reinterpret_cast<HFONT>(SendMessageW(dialog, WM_GETFONT, 0, 0)));
        SetBkMode(item->hDC, TRANSPARENT); SetTextColor(item->hDC, disabled ? RGB(136,136,136) : RGB(230,230,230));
        wchar_t text[128]{}; GetWindowTextW(item->hwndItem, text, 128);
        RECT rect = item->rcItem; DrawTextW(item->hDC, text, -1, &rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(item->hDC, oldFont); return TRUE;
    }
    if (message == WM_ACTIVATE && LOWORD(wParam) == WA_INACTIVE) {
        listening = false; heldCaptureKey = 0; refreshCapture(dialog);
    }
    if (message == WM_DESTROY) {
        DeleteObject(dialogBrush); dialogBrush = nullptr; listening = false; heldCaptureKey = 0;
        DeleteObject(dialogFont); dialogFont = nullptr;
    }
    if (message == WM_COMMAND) {
        switch (LOWORD(wParam)) {
        case 202:
            listening = true; heldCaptureKey = 0; setDialogError(dialog, L"");
            refreshCapture(dialog); SetFocus(GetDlgItem(dialog, 202)); return TRUE;
        case 203:
            pendingShortcut = VK_F3; listening = false; heldCaptureKey = 0;
            setDialogError(dialog, L""); refreshCapture(dialog); return TRUE;
        case IDCANCEL: EndDialog(dialog, IDCANCEL); return TRUE;
        case IDOK: {
            if (listening) return TRUE;
            const auto value = std::to_wstring(pendingShortcut);
            if (settings.empty() || !WritePrivateProfileStringW(L"Display", L"Hotkey", value.c_str(), settings.c_str())) {
                setDialogError(dialog, L"保存失败，请检查用户目录权限。"); return TRUE;
            }
            shortcut = pendingShortcut; EndDialog(dialog, IDOK); return TRUE;
        }
        }
    }
    return FALSE;
}
