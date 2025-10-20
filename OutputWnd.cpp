// OutputWnd.cpp : implementation of the COutputWnd class
//
#include "pch.h"
#include "framework.h"
#include "PE250925.h"
#include "OutputWnd.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

// ===== COutputList ===================================================
BEGIN_MESSAGE_MAP(COutputList, CListBox)
    ON_WM_CONTEXTMENU()
END_MESSAGE_MAP()

void COutputList::OnContextMenu(CWnd*, CPoint /*pt*/)
{
    // 必要なら右クリックメニュー実装
}
void COutputList::OnEditCopy() {}
void COutputList::OnEditClear() { ResetContent(); }
void COutputList::OnViewOutput() {}

// ===== COutputWnd ====================================================
BEGIN_MESSAGE_MAP(COutputWnd, CDockablePane)
    ON_WM_CREATE()
    ON_WM_SIZE()
END_MESSAGE_MAP()

COutputWnd::COutputWnd() noexcept {}
COutputWnd::~COutputWnd() {}

int COutputWnd::OnCreate(LPCREATESTRUCT lpCreateStruct)
{
    if (CDockablePane::OnCreate(lpCreateStruct) == -1)
        return -1;

#ifndef _AFX_NO_RICHEDIT_SUPPORT
    // 念のため（多重呼び出し安全）
    AfxInitRichEdit2();
#endif

    CRect rectDummy(0, 0, 0, 0);

    // タブ本体
    if (!m_wndTabs.Create(CMFCTabCtrl::STYLE_3D, rectDummy, this, 1))
        return -1;

    // 既存の3つのリスト
    const DWORD lbStyle = WS_CHILD | WS_VISIBLE | LBS_NOINTEGRALHEIGHT | WS_HSCROLL | WS_VSCROLL;
    if (!m_wndOutputBuild.Create(lbStyle, rectDummy, &m_wndTabs, 2)) return -1;
    if (!m_wndOutputDebug.Create(lbStyle, rectDummy, &m_wndTabs, 3)) return -1;
    if (!m_wndOutputFind.Create(lbStyle, rectDummy, &m_wndTabs, 4)) return -1;

    // Serial タブ（RichEdit、読み取り専用）
    const DWORD reStyle = WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL;
    if (!m_wndSerial.Create(reStyle, rectDummy, &m_wndTabs, 5)) return -1;

    // タブ登録
    m_wndTabs.AddTab(&m_wndOutputBuild, _T("Build"), (UINT)-1, FALSE);
    m_wndTabs.AddTab(&m_wndOutputDebug, _T("Debug"), (UINT)-1, FALSE);
    m_wndTabs.AddTab(&m_wndOutputFind, _T("Find"), (UINT)-1, FALSE);
    m_wndTabs.AddTab(&m_wndSerial, _T("Serial"), (UINT)-1, FALSE);

    UpdateFonts();
    AdjustLayout();

    // デフォルトメッセージ
    AddString(0, _T("Build output is displayed here."));
    AddString(1, _T("Debug output is displayed here."));
    AddString(2, _T("Find results are displayed here."));
    if (::IsWindow(m_wndSerial.m_hWnd))
        SerialLog(_T("INFO"), _T("Serial log ready."), RGB(120, 120, 120));

    return 0;
}

void COutputWnd::OnSize(UINT nType, int cx, int cy)
{
    CDockablePane::OnSize(nType, cx, cy);
    AdjustLayout();
}

void COutputWnd::AdjustLayout()
{
    if (!GetSafeHwnd()) return;

    CRect rc;
    GetClientRect(rc);
    m_wndTabs.SetWindowPos(nullptr, rc.left, rc.top, rc.Width(), rc.Height(),
        SWP_NOACTIVATE | SWP_NOZORDER);
}

void COutputWnd::UpdateFonts()
{
    // 固定幅フォント推奨
    LOGFONT lf{};
    lf.lfPitchAndFamily = FIXED_PITCH | FF_MODERN;
    _tcscpy_s(lf.lfFaceName, _T("Consolas"));
    lf.lfHeight = -12;

    m_Font.DeleteObject();
    m_Font.CreateFontIndirect(&lf);

    if (::IsWindow(m_wndOutputBuild.m_hWnd)) m_wndOutputBuild.SetFont(&m_Font);
    if (::IsWindow(m_wndOutputDebug.m_hWnd)) m_wndOutputDebug.SetFont(&m_Font);
    if (::IsWindow(m_wndOutputFind.m_hWnd))  m_wndOutputFind.SetFont(&m_Font);
    if (::IsWindow(m_wndSerial.m_hWnd))      m_wndSerial.SetFont(&m_Font);
}

void COutputWnd::AddString(UINT tab, LPCTSTR s)
{
    switch (tab)
    {
    case 0: if (::IsWindow(m_wndOutputBuild.m_hWnd)) m_wndOutputBuild.AddString(s); break;
    case 1: if (::IsWindow(m_wndOutputDebug.m_hWnd)) m_wndOutputDebug.AddString(s); break;
    case 2: if (::IsWindow(m_wndOutputFind.m_hWnd))  m_wndOutputFind.AddString(s);  break;
    default: break;
    }
}

void COutputWnd::AppendLog(const CString& msg, COLORREF /*col*/)
{
    // 既存互換：Build → Debug → Find へフォールバックで追記
    if (::IsWindow(m_wndOutputBuild.m_hWnd))
    {
        m_wndOutputBuild.AddString(msg);
        m_wndOutputBuild.SetCurSel(m_wndOutputBuild.GetCount() - 1);
        return;
    }
    if (::IsWindow(m_wndOutputDebug.m_hWnd))
    {
        m_wndOutputDebug.AddString(msg);
        m_wndOutputDebug.SetCurSel(m_wndOutputDebug.GetCount() - 1);
        return;
    }
    if (::IsWindow(m_wndOutputFind.m_hWnd))
    {
        m_wndOutputFind.AddString(msg);
        m_wndOutputFind.SetCurSel(m_wndOutputFind.GetCount() - 1);
        return;
    }
    TRACE(L"%s\n", msg.GetString());
}

// ==== Serial（色付き） ===============================================

// 時刻 "HH:MM:SS.mmm"
static CString NowHHMMSSmmm()
{
    SYSTEMTIME st; ::GetLocalTime(&st);
    CString s; s.Format(_T("%02d:%02d:%02d.%03d"),
        st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    return s;
}

void COutputWnd::SerialLog(LPCTSTR tag, LPCTSTR text, COLORREF color)
{
    if (!::IsWindow(m_wndSerial.m_hWnd)) return;

    // 末尾へキャレット移動
    const long len = m_wndSerial.GetWindowTextLength();
    m_wndSerial.SetSel(len, len);

    // 色設定
    CHARFORMAT2 cf{}; cf.cbSize = sizeof(CHARFORMAT2);
    cf.dwMask = CFM_COLOR;
    cf.crTextColor = color;
    m_wndSerial.SetSelectionCharFormat(cf);

    // 1行書式
    CString line;
    line.Format(_T("%s [%s] %s\r\n"),
        NowHHMMSSmmm().GetString(),
        tag ? tag : _T(""),
        text ? text : _T(""));

    // 追記
    m_wndSerial.ReplaceSel(line, FALSE);

    // 自動スクロール
    m_wndSerial.LineScroll(m_wndSerial.GetLineCount());
}
