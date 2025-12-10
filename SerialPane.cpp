// SerialPane.cpp
#include "pch.h"
#include "resource.h"                 // ★ これを必ず入れる
#include "SerialPane.h"
#include "MainFrm.h"

#ifdef _DEBUG
#define new DEBUG_NEW                  // ★ ここはこの 1 行だけ
#endif

IMPLEMENT_DYNAMIC(CSerialPane, CDockablePane)

namespace {
    constexpr UINT IDC_SERIAL_OUTPUT = 0xF201;
    constexpr UINT IDC_SERIAL_CMD = 0xF202;
    constexpr UINT IDC_SERIAL_SEND = 0xF203;
    constexpr UINT IDC_SERIAL_SIM = 0xF204;
}

BEGIN_MESSAGE_MAP(CSerialPane, CDockablePane)
    ON_WM_CREATE()
    ON_WM_SIZE()
    ON_WM_DESTROY()
    ON_BN_CLICKED(IDC_SERIAL_SEND, &CSerialPane::OnClickSend)
    ON_BN_CLICKED(IDC_SERIAL_SIM, &CSerialPane::OnClickSim)
END_MESSAGE_MAP()

CSerialPane::CSerialPane() {}
CSerialPane::~CSerialPane() {}

int CSerialPane::OnCreate(LPCREATESTRUCT lpCreateStruct)
{
    if (CDockablePane::OnCreate(lpCreateStruct) == -1) return -1;

    const DWORD outStyle = WS_CHILD | WS_VISIBLE | WS_TABSTOP |
        ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY | WS_VSCROLL | WS_BORDER;

    const DWORD cmdStyle = WS_CHILD | WS_VISIBLE | WS_TABSTOP |
        ES_LEFT | ES_AUTOHSCROLL | WS_BORDER;

    const DWORD btnStyle = WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON;
    const DWORD chkStyle = WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX;

    CRect rc(0, 0, 0, 0);
    if (!m_output.Create(outStyle, rc, this, IDC_SERIAL_OUTPUT)) return -1;
    if (!m_cmd.Create(cmdStyle, rc, this, IDC_SERIAL_CMD))       return -1;
    if (!m_btnSend.Create(L"送信", btnStyle, rc, this, IDC_SERIAL_SEND)) return -1;
    if (!m_chkSim.Create(L"SIM(疑似)", chkStyle, rc, this, IDC_SERIAL_SIM)) return -1;
    // ※ Run1010Stub 用ボタンは「デバッグ画面」に置く想定なので、ここでは作っていない

    // 既定フォント
    HFONT hGui = (HFONT)::GetStockObject(DEFAULT_GUI_FONT);
    if (hGui) {
        m_output.SendMessage(WM_SETFONT, (WPARAM)hGui, FALSE);
        m_cmd.SendMessage(WM_SETFONT, (WPARAM)hGui, FALSE);
        m_btnSend.SendMessage(WM_SETFONT, (WPARAM)hGui, FALSE);
        m_chkSim.SendMessage(WM_SETFONT, (WPARAM)hGui, FALSE);
    }

    // 疑似受信はエコーバック
    m_stub.setOnLine([this](const std::wstring& ln) {
        AppendLog(L"<< " + ln);
        });

    // 既定は Arduino(実機) モード
    m_chkSim.SetCheck(BST_UNCHECKED);
    SetSimMode(false);

    AppendLog(L"<< Ctrl+L で上部コマンド欄の表示切替可。ここは専用の簡易プロンプトです。");
    AppendLog(L"<< 実機: そのままコマンド送信（例: MODE,RUN / GET,STATUS / HOME）");
    AppendLog(L"<< 疑似: SIM,～ 形式で送信（例: SIM,STATUS,TOGGLE / SIM,EVENT,ESTOP）");

    return 0;
}

void CSerialPane::OnSize(UINT nType, int cx, int cy)
{
    CDockablePane::OnSize(nType, cx, cy);
    if (!::IsWindow(m_output.GetSafeHwnd())) return;

    const int pad = 6;
    const int btnW = 72;
    const int chkW = 90;
    const int cmdH = 22;

    CRect rc; GetClientRect(&rc);

    CRect rcOut = rc;
    rcOut.DeflateRect(pad, pad, pad, pad + cmdH + pad);
    m_output.MoveWindow(rcOut);

    CRect rcCmd(rc.left + pad,
        rcOut.bottom + pad,
        rc.right - pad - btnW - pad - chkW,
        rc.bottom - pad);

    CRect rcSend(rcCmd.right + pad,
        rcCmd.top,
        rcCmd.right + pad + btnW,
        rcCmd.bottom);

    CRect rcSim(rcSend.right + pad,
        rcCmd.top,
        rcSend.right + pad + chkW,
        rcCmd.bottom);

    m_cmd.MoveWindow(rcCmd);
    m_btnSend.MoveWindow(rcSend);
    m_chkSim.MoveWindow(rcSim);
}

BOOL CSerialPane::PreTranslateMessage(MSG* pMsg)
{
    if (pMsg->message == WM_KEYDOWN && pMsg->hwnd == m_cmd.GetSafeHwnd()) {
        if (pMsg->wParam == VK_RETURN) { OnSend(); return TRUE; }
        if (pMsg->wParam == VK_ESCAPE) { m_cmd.SetWindowTextW(L""); return TRUE; }
    }
    return CDockablePane::PreTranslateMessage(pMsg);
}

void CSerialPane::OnDestroy()
{
    CDockablePane::OnDestroy();
}

void CSerialPane::AppendLog(const std::wstring& s)
{
    if (!m_output.GetSafeHwnd()) return;
    CString line(s.c_str()); line += _T("\r\n");
    m_output.SetSel(-1, -1);
    m_output.ReplaceSel(line);
}

void CSerialPane::SetSimMode(bool on)
{
    m_simMode = on;
    if (on) {
        AppendLog(L"<< SIM MODE: 実機へは送信しません。SIM,～ か GET,STATUS を使ってください。");
    }
    else {
        AppendLog(L"<< ARDUINO MODE: 実機へ送信します。");
    }
}

void CSerialPane::OnClickSend()
{
    OnSend();
}

void CSerialPane::OnClickSim()
{
    const BOOL on = (m_chkSim.GetCheck() == BST_CHECKED);
    SetSimMode(on ? true : false);
}

void CSerialPane::OnSend()
{
    CString s; m_cmd.GetWindowText(s); s.Trim();
    if (s.IsEmpty()) return;

    AppendLog(L">> " + std::wstring(s));

    // メインフレーム取得
    auto* pMF = DYNAMIC_DOWNCAST(CMainFrame, AfxGetMainWnd());

    if (m_simMode) {
        // 疑似：基本は SIM,～ をそのまま MainFrame の Exec へ
        if (pMF) pMF->ExecCommandLine(s);
        else     m_stub.sendLine(s); // 念のためローカルエコー
    }
    else {
        // 実機：MainFrame に委譲（m_comm が送信）
        if (pMF) pMF->ExecCommandLine(s);
    }

    m_cmd.SetWindowTextW(L"");
    m_cmd.SetFocus();
}


