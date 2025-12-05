//CmdConsole.cpp

#include "pch.h"
#include "CmdConsole.h"

bool CmdConsole::create(CWnd* parent, UINT idEdit)
{
    m_parent = parent;
    DWORD st = WS_CHILD | WS_BORDER | ES_LEFT | ES_AUTOHSCROLL;
    BOOL ok = m_edit.Create(st, CRect(0, 0, 0, 0), parent, idEdit);
    if (!ok) { TRACE(L"[ERR] CmdConsole Create failed\n"); return false; }

    // フォント：StatusBar があれば流用
    CStatusBar* sb = nullptr;
    if (auto* f = dynamic_cast<CFrameWndEx*>(parent)) {
        // nothing – 呼び出し元がフォント設定する場合もある
    }
    HFONT hGui = (HFONT)::GetStockObject(DEFAULT_GUI_FONT);
    if (hGui) m_edit.SendMessage(WM_SETFONT, (WPARAM)hGui, FALSE);

    return true;
}

void CmdConsole::show(BOOL on)
{
    m_visible = on;
    if (on) {
        CRect rcClient; m_parent->GetClientRect(&rcClient);
        // 下部に配置（StatusBarの上）
        int h = 22;
        m_edit.SetWindowPos(nullptr, rcClient.left, rcClient.bottom - h, rcClient.Width(), h, SWP_SHOWWINDOW);
        m_edit.SetWindowText(L"");
        m_edit.BringWindowToTop();
        m_edit.SetFocus();
    }
    else {
        m_edit.ShowWindow(SW_HIDE);
    }
}

void CmdConsole::onKey(MSG* pMsg, std::function<void(const CString&)> submit, std::function<void()> onEsc)
{
    if (!m_visible) return;
    if (pMsg->hwnd != m_edit.m_hWnd || pMsg->message != WM_KEYDOWN) return;
    if (pMsg->wParam == VK_RETURN) {
        CString s; m_edit.GetWindowText(s); s.Trim();
        if (!s.IsEmpty()) submit(s);
        m_edit.SetWindowText(L"");
    }
    else if (pMsg->wParam == VK_ESCAPE) {
        onEsc();
    }
}

std::vector<CString> CmdConsole::SplitCSV(const CString& s)
{
    std::vector<CString> out; int pos = 0;
    while (pos <= s.GetLength()) {
        int comma = s.Find(L',', pos);
        if (comma < 0) { out.push_back(s.Mid(pos)); break; }
        out.push_back(s.Mid(pos, comma - pos));
        pos = comma + 1;
    }
    for (auto& t : out) t.Trim();
    return out;
}
