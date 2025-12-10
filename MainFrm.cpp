// MainFrm.cpp : CMainFrame クラスの実装
// ----------------------------------------------------------------------------
/* このファイルの役割
 - UIフレーム（メニュー/ツールバー/ドッキング/ステータスバー）初期化
 - 受信行の処理（EventRouter 経由）とUI反映
 - シリアル通信ラッパ ArduinoCommCSV の操作ハンドラ
 - 画像検査ランタイム（RunEngine）の開始/停止とログ連携
 - 音声通知（AudioNotifier）とミュート表示の管理
 - 簡易コンソール（CmdConsole：Ctrl+L）とSIM受信注入
 - 色付きシリアルログの受け取り（OutputWnd 経由）
*/
// ----------------------------------------------------------------------------

#include "pch.h"
#include "framework.h"
#include "PE250925.h"

#include "motion/ArduinoComm_CSV.h"
#include "SerialLogHelper.h"
#include "MotionMessages.h"
#include "ConfigIni.h"
#include "CPhotometricCaptureThread.h"


#include <mmsystem.h>
#include <filesystem>
#include <vector>
#include <string>
#include <mutex>
#include <atomic>
#include <thread>
#pragma comment(lib, "winmm.lib")

#include "PE250925View.h"
#include "PE250925Doc.h"
#include "MainFrm.h"

// 追加ヘッダ
#include "notify/AudioNotifier.h"
#include "ui/CmdConsole.h"
#include "runtime/RunEngine.h"
#include "comm/EventRouter.h"
#include "util/Strings.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

// ★★★ これが不足していたため LNK エラーになっていました
IMPLEMENT_DYNCREATE(CMainFrame, CFrameWndEx)

static UINT indicators[] =
{
    ID_SEPARATOR,       // 0: ステータス要約
    ID_SEPARATOR,       // 1: 音声 ON/OFF 表示
    ID_INDICATOR_CAPS,
    ID_INDICATOR_NUM,
    ID_INDICATOR_SCRL,
};

BEGIN_MESSAGE_MAP(CMainFrame, CFrameWndEx)
    ON_WM_CREATE()
    ON_COMMAND(ID_VIEW_CUSTOMIZE, &CMainFrame::OnViewCustomize)
    ON_REGISTERED_MESSAGE(AFX_WM_CREATETOOLBAR, &CMainFrame::OnToolbarCreateNew)
    ON_COMMAND_RANGE(ID_VIEW_APPLOOK_WIN_2000, ID_VIEW_APPLOOK_WINDOWS_7, &CMainFrame::OnApplicationLook)
    ON_UPDATE_COMMAND_UI_RANGE(ID_VIEW_APPLOOK_WIN_2000, ID_VIEW_APPLOOK_WINDOWS_7, &CMainFrame::OnUpdateApplicationLook)
    ON_WM_SETTINGCHANGE()

    // === Motion CSV ===
    ON_MESSAGE(WM_APP_SERIAL_LINE, &CMainFrame::OnSerialLine)
    ON_MESSAGE(WM_APP_REQ_DONE, &CMainFrame::OnReqDone)
    ON_COMMAND(ID_SERIAL_CONNECT, &CMainFrame::OnSerialConnect)
    ON_COMMAND(ID_SERIAL_DISCONNECT, &CMainFrame::OnSerialDisconnect)
    ON_COMMAND(ID_CMD_HOME, &CMainFrame::OnCmdHome)
    ON_COMMAND(ID_CMD_MOVE2, &CMainFrame::OnCmdMove2)
    ON_COMMAND(ID_CMD_STOP, &CMainFrame::OnCmdStop)
    ON_COMMAND(ID_CMD_RESET, &CMainFrame::OnCmdReset)
    ON_COMMAND(ID_MODE_RUN, &CMainFrame::OnModeRun)
    ON_COMMAND(ID_MODE_STOP, &CMainFrame::OnModeStop)
    ON_COMMAND(ID_TOGGLE_MUTE, &CMainFrame::OnToggleMute)

    // ホットキー/タイマ/破棄
    ON_WM_HOTKEY()
    ON_WM_TIMER()
    ON_WM_DESTROY()

    // 色付きログ（OutputWnd 経由）
    ON_MESSAGE(WM_APP_APPEND_LOG, &CMainFrame::OnAppendLog)

END_MESSAGE_MAP()

CMainFrame::CMainFrame() noexcept
    : m_state(UiState::Idle)
{
    theApp.m_nAppLook = theApp.GetInt(_T("ApplicationLook"), ID_VIEW_APPLOOK_VS_2008);
}
CMainFrame::~CMainFrame() {}

int CMainFrame::OnCreate(LPCREATESTRUCT lpCreateStruct)
{
    if (CFrameWndEx::OnCreate(lpCreateStruct) == -1) return -1;

    // メニュー/ツールバー/ステータスバー
    if (!m_wndMenuBar.Create(this)) { TRACE0("メニュー バー作成失敗\n"); return -1; }
    m_wndMenuBar.SetPaneStyle(m_wndMenuBar.GetPaneStyle() | CBRS_SIZE_DYNAMIC | CBRS_TOOLTIPS | CBRS_FLYBY);
    CMFCPopupMenu::SetForceMenuFocus(FALSE);

    if (!m_wndToolBar.CreateEx(this, TBSTYLE_FLAT,
        WS_CHILD | WS_VISIBLE | CBRS_TOP | CBRS_GRIPPER | CBRS_TOOLTIPS | CBRS_FLYBY | CBRS_SIZE_DYNAMIC) ||
        !m_wndToolBar.LoadToolBar(theApp.m_bHiColorIcons ? IDR_MAINFRAME_256 : IDR_MAINFRAME)) {
        TRACE0("ツールバー作成失敗\n"); return -1;
    }

    CString strToolBarName; VERIFY(strToolBarName.LoadString(IDS_TOOLBAR_STANDARD));
    m_wndToolBar.SetWindowText(strToolBarName);
    CString strCustomize;  VERIFY(strCustomize.LoadString(IDS_TOOLBAR_CUSTOMIZE));
    m_wndToolBar.EnableCustomizeButton(TRUE, ID_VIEW_CUSTOMIZE, strCustomize);

    m_wndMenuBar.EnableDocking(CBRS_ALIGN_ANY);
    m_wndToolBar.EnableDocking(CBRS_ALIGN_ANY);
    EnableDocking(CBRS_ALIGN_ANY);
    DockPane(&m_wndMenuBar);
    DockPane(&m_wndToolBar);

    CDockingManager::SetDockingMode(DT_SMART);
    EnableAutoHidePanes(CBRS_ALIGN_ANY);

    if (!m_wndStatusBar.Create(this) ||
        !m_wndStatusBar.SetIndicators(indicators, (int)(sizeof(indicators) / sizeof(UINT))))
    {
        TRACE0("ステータスバー作成失敗\n");
        return -1;
    }
    m_wndStatusBar.SetPaneInfo(0, ID_SEPARATOR, SBPS_STRETCH, 0);
    m_wndStatusBar.SetPaneInfo(1, ID_SEPARATOR, 0, 0);
    m_wndStatusBar.SetPaneText(0, L"Ready");
    m_wndStatusBar.SetPaneText(1, L"音声: ON(🔊)");
    CMFCToolBar::AddToolBarForImageCollection(IDR_MENU_IMAGES, theApp.m_bHiColorIcons ? IDB_MENU_IMAGES_24 : 0);

    // 既存ドッキングウィンドウ生成
    if (!CreateDockingWindows()) { TRACE0("ドッキング ウィンドウ作成失敗\n"); return -1; }
    m_wndOutput.UpdateFonts();

    // ★ OutputWnd を下部に確実に表示
    m_wndOutput.EnableDocking(CBRS_ALIGN_ANY);
    m_wndOutput.ShowPane(TRUE, FALSE, TRUE);
    m_wndOutput.SetAutoHideMode(FALSE, CBRS_ALIGN_BOTTOM);
    m_wndOutput.DockToFrameWindow(CBRS_ALIGN_BOTTOM);
    m_wndOutput.ShowWindow(SW_SHOW);
    m_wndOutput.UpdateWindow();

    // CmdConsole 作成
    m_cmd.create(this);

    // Ctrl+L ホットキー
    ::RegisterHotKey(m_hWnd, 7, MOD_CONTROL, 'L');

    // Serial Pane（左側）
    const UINT ID_VIEW_SERIALPANE = 12345;
    if (!m_wndSerial.Create(L"Serial", this, CRect(0, 0, 320, 220), TRUE, ID_VIEW_SERIALPANE,
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | CBRS_LEFT))
        return -1;
    m_wndSerial.EnableDocking(CBRS_ALIGN_ANY);
    DockPane(&m_wndSerial);
    // ★ SerialPane を左に確実に表示
    m_wndSerial.ShowPane(TRUE, FALSE, TRUE);
    m_wndSerial.SetAutoHideMode(FALSE, CBRS_ALIGN_LEFT);
    m_wndSerial.DockToFrameWindow(CBRS_ALIGN_LEFT);
    m_wndSerial.ShowWindow(SW_SHOW);
    m_wndSerial.UpdateWindow();

    // ★ Arduino 通信設定を ini から読み込み
    //   PEConfig.ini 例:
    //   [Arduino]
    //   Port=STUB        ; 実機未接続時は STUB のままでOK（現在のスタブ動作と同じ）
    //   BaudRate=115200
    std::wstring port = ReadIniString(L"Arduino", L"Port", L"STUB");
    int baud = ReadIniInt(L"Arduino", L"BaudRate", 115200);

    // 起動時は ini の設定で自動接続
    m_comm.Open(port, static_cast<uint32_t>(baud), m_hWnd);

    // RunEngine 配線
    RunSignals sig;
    sig.uiLog = [this](const std::wstring& s) { SetMessageText(s.c_str()); };
    sig.serialLog = [this](const std::wstring& s) { // 色付きログ（青）
        auto* p = new CString(s.c_str());
        PostMessage(WM_APP_APPEND_LOG, (WPARAM)RGB(64, 128, 255), (LPARAM)p);
        };
    sig.onComplete = [this]() {
        m_lastCmdTok = L"COMPLETE";
        Sim_PostLine(L"OK"); // → OnSerialLine の COMPLETE ハンドリングへ
        };
    sig.onError = [this]() {
        // 必要に応じてERR注入など
        };
    m_run.setSignals(sig);

    MotionAdapter adp;
    adp.Home = [this]() { m_lastCmdTok = L"HOME";  m_comm.AsyncHome(); };
    adp.MoveX = [this](double dx) { m_lastCmdTok = L"MOVE2"; m_comm.AsyncMoveX(dx); };
    adp.MoveY = [this](double dy) { m_lastCmdTok = L"MOVE2"; m_comm.AsyncMoveY(dy); };
    adp.Move2 = [this](double dx, double dy) { m_lastCmdTok = L"MOVE2"; m_comm.AsyncMove2(dx, dy); };
    adp.getOkSeq = [this]() { return (int)m_okSeq.load(); };
    adp.waitOkSince = [this](int before, int timeout_ms) {
        const ULONGLONG start = ::GetTickCount64();
        while ((int)m_okSeq.load() <= before) {
            if ((::GetTickCount64() - start) >= static_cast<ULONGLONG>(timeout_ms)) return false;
            ::Sleep(5);
        }
        return true;
        };
    adp.postOkForComplete = [this]() { m_lastCmdTok = L"COMPLETE"; Sim_PostLine(L"OK"); };
    m_run.setMotion(adp);

    // ★ 起動時デバイスチェック（カメラ）
    m_run.probeCameraOnStartup();

    return 0;
}


BOOL CMainFrame::PreTranslateMessage(MSG* pMsg)
{
    // F9 ミュート
    if (pMsg->message == WM_KEYDOWN && pMsg->wParam == VK_F9) { OnToggleMute(); return TRUE; }
    // 簡易コンソール
    m_cmd.onKey(pMsg,
        [this](const CString& s) { ExecCommandLine(s); },
        [this]() { ShowCmdEdit(FALSE); }
    );
    return CFrameWndEx::PreTranslateMessage(pMsg);
}

void CMainFrame::OnSerialConnect() {
    if (!m_comm.Open(L"COM5", 115200, m_hWnd)) AfxMessageBox(L"シリアル接続に失敗しました");
    else SetMessageText(L"Serial OPEN");
}
void CMainFrame::OnSerialDisconnect() {
    m_comm.Close(); SetMessageText(L"Serial CLOSE");
}

void CMainFrame::OnCmdHome() { m_lastCmdTok = L"HOME";      m_comm.AsyncHome(); }
void CMainFrame::OnCmdMove2() { m_lastCmdTok = L"MOVE2";     m_comm.AsyncMove2(100.0, 50.0); }
void CMainFrame::OnCmdStop() { m_lastCmdTok = L"STOP";      m_comm.AsyncStop(); }
void CMainFrame::OnCmdReset() { m_lastCmdTok = L"RESET";     m_comm.AsyncReset(); }
void CMainFrame::OnModeRun() { m_lastCmdTok = L"MODE,RUN";  m_comm.AsyncModeRun(); }
void CMainFrame::OnModeStop() { m_lastCmdTok = L"MODE,STOP"; m_comm.AsyncModeStop(); }

void CMainFrame::OnToggleMute() {
    m_audio.setMute(!m_audio.isMute());
    m_wndStatusBar.SetPaneText(1, m_audio.isMute() ? L"音声: OFF(🔇)" : L"音声: ON(🔊)");
}

LRESULT CMainFrame::OnSerialLine(WPARAM, LPARAM lp)
{
    // lParam には new CString(...) が入ってくる契約
    auto ptr = std::unique_ptr<CString>(reinterpret_cast<CString*>(lp));
    if (!ptr) return 0;

    CString line = *ptr;
    line.Trim();

    // Docへ転送
    if (auto* v = DYNAMIC_DOWNCAST(CPE250925View, GetActiveView())) {
        if (auto* doc = v->GetDocument()) {
            CStringA a(line);
            doc->OnSerialLine(std::string(a));
        }
    }

    // Router で処理
    RouterCtx ctx;
    ctx.setMessage = [this](const std::wstring& s) { SetMessageText(s.c_str()); };
    ctx.updateStatusBar = [this]() { UpdateStatusBar(); };
    ctx.setState = [this](UiState st) { m_state = st; };
    ctx.setMode = [this](const CString& m) { m_mode = m; };
    ctx.audio = &m_audio;
    ctx.startRun = [this]() { m_run.start(); };
    ctx.stopRun = [this]() { m_run.stop(); };
    ctx.sendHOME = [this]() { OnCmdHome(); };
    ctx.sendMODE_RUN = [this]() { OnModeRun(); };
    ctx.sendMODE_STOP = [this]() { OnModeStop(); };
    ctx.setLastToken = [this](const CString& t) { m_lastCmdTok = t; };
    ctx.simPost = [this](const wchar_t* s) { Sim_PostLine(s); };

    EventRouter router(ctx);

    // OK は直前トークンに従ってUI更新（元実装踏襲）
    if (line == L"OK") {
        if (m_lastCmdTok == L"HOME") {
            m_state = UiState::Ready;
            m_mode = L"STOP";
            SetMessageText(L"OK(HOME)");
            Sim_PostLine(L"UI,STATUS,READY");
        }
        else if (m_lastCmdTok == L"MODE,RUN") {
            m_mode = L"RUN";
            m_state = UiState::Run;
            m_audio.play(AudioEvent::RunStart);
            SetMessageText(L"OK(MODE,RUN)");
            Sim_PostLine(L"UI,STATUS,RUN");
            m_run.start();
        }
        else if (m_lastCmdTok == L"MODE,STOP") {
            m_mode = L"STOP";
            SetMessageText(L"OK(MODE,STOP)");
            Sim_PostLine(L"UI,STATUS,READY");
            m_run.stop();
        }
        else if (m_lastCmdTok == L"RESET") {
            m_state = UiState::Ready;
            m_mode = L"STOP";
            SetMessageText(L"OK(RESET)");
        }
        else if (m_lastCmdTok == L"MOVE2") {
            m_state = UiState::Run;
            m_mode = L"RUN";
            SetMessageText(L"OK(MOVE2)");
        }
        else if (m_lastCmdTok == L"COMPLETE") {
            m_state = UiState::Complete;
            m_mode = L"STOP";
            m_audio.play(AudioEvent::Complete);
            SetMessageText(L"OK(COMPLETE)");
            Sim_PostLine(L"UI,STATUS,COMPLETE");
        }
        else {
            SetMessageText(L"OK");
        }

        ++m_okSeq;
        UpdateStatusBar();
        return 0;
    }

    // それ以外は EventRouter に任せる
    router.onSerialLine(line, (int&)m_okSeq);
    return 0;
}


LRESULT CMainFrame::OnReqDone(WPARAM, LPARAM lp)
{
    std::unique_ptr<CString> p((CString*)lp); if (!p) return 0;
    CString s = *p; s.Trim();
    if (s == L"OK") {
        SetMessageText(L"OK");
        // OK本体は OnSerialLine 側で ++m_okSeq 済み
    }
    else if (s.Left(4) == L"ERR,") {
        m_audio.play(AudioEvent::Error);
        SetMessageText(s);
    }
    else {
        SetMessageText(s);
    }
    return 0;
}

void CMainFrame::UpdateStatusBar()
{
    CString s; s.Format(L"STATE:%d(%s) MODE:%s ERR:%d  X=%.3f Y=%.3f  P=%d W=%d",
        (int)m_state, CString(ToJP(m_state).data()).GetString(),
        m_mode.GetString(), m_err, m_x, m_y, m_pallet, m_work);
    m_wndStatusBar.SetPaneText(0, s);
}

void CMainFrame::ShowCmdEdit(BOOL on) { m_cmd.show(on); m_cmdVisible = on ? TRUE : FALSE; }

void CMainFrame::OnHotKey(UINT id, UINT, UINT)
{
    if (id == 7) { ShowCmdEdit(!m_cmdVisible); return; }  // Ctrl+L
    CFrameWndEx::OnHotKey(id, 0, 0);
}

// === 簡易コンソール実行 ===
void CMainFrame::ExecCommandLine(const CString& line)
{
    if (line.IsEmpty()) return;

    if (line.Left(4).CompareNoCase(L"SIM,") == 0) {
        CString rest = line.Mid(4);
        Sim_PostLine(rest); return;
    }

    auto tok = CmdConsole::SplitCSV(line); if (tok.empty()) return;
    auto eq = [&](LPCWSTR a, LPCWSTR b) { return _wcsicmp(a, b) == 0; };

    if (eq(tok[0], L"HOME")) { OnCmdHome(); return; }

    if (eq(tok[0], L"MODE") && tok.size() >= 2) {
        if (eq(tok[1], L"RUN")) { OnModeRun();  return; }
        if (eq(tok[1], L"STOP")) { OnModeStop(); return; }
    }
    if (eq(tok[0], L"RESET")) { OnCmdReset(); return; }
    if (eq(tok[0], L"STOP")) { OnCmdStop();  return; }

    if (eq(tok[0], L"MOVE_ABS") && tok.size() >= 3) {
        if (eq(tok[1], L"X")) { m_lastCmdTok = L"MOVE2"; m_comm.AsyncMoveX(_wtof(tok[2])); return; }
        if (eq(tok[1], L"Y")) { m_lastCmdTok = L"MOVE2"; m_comm.AsyncMoveY(_wtof(tok[2])); return; }
    }
    if (eq(tok[0], L"MOVE2_ABS") && tok.size() >= 3) {
        m_lastCmdTok = L"MOVE2"; m_comm.AsyncMove2(_wtof(tok[1]), _wtof(tok[2])); return;
    }

    if (eq(tok[0], L"COMPLETE")) {
        m_lastCmdTok = L"COMPLETE"; Sim_PostLine(L"OK"); return;
    }

    SetMessageText(L"[CMD] 未対応コマンド: " + line);
}

// 受信の擬似注入
void CMainFrame::Sim_PostLine(LPCWSTR s)
{
    auto p = new CString(s);
    PostMessage(WM_APP_SERIAL_LINE, 0, (LPARAM)p);

    if (auto* v = DYNAMIC_DOWNCAST(CPE250925View, GetActiveView())) {
        if (auto* doc = v->GetDocument()) {
            CStringA a(s);
            doc->OnSerialLine(std::string(a));
        }
    }
}

LRESULT CMainFrame::OnAppendLog(WPARAM wParam, LPARAM lParam)
{
    std::unique_ptr<CString> p((CString*)lParam);
    if (!p) return 0;
    const COLORREF col = static_cast<COLORREF>(wParam);
    const CString  msg = *p;

    m_wndStatusBar.SetPaneText(0, msg);
    m_wndOutput.SerialLog(_T("LOG"), msg, col);
    return 0;
}

LRESULT CMainFrame::OnCaptureLog(WPARAM, LPARAM lParam)
{
    std::unique_ptr<CString> p(reinterpret_cast<CString*>(lParam));
    if (!p) return 0;

    CString s;
    s.Format(L"[CAP] %s", (LPCWSTR)*p);

    auto* q = new CString(s);
    PostMessage(WM_APP_APPEND_LOG,
        (WPARAM)RGB(0, 160, 0),
        (LPARAM)q);

    return 0;
}


void CMainFrame::OnDestroy()
{
    CFrameWndEx::OnDestroy();
    m_run.stop();
    UnregisterHotKey(m_hWnd, 7);
    m_comm.Close();
}

// ====== ここからヘッダ宣言分の不足実装 ======

BOOL CMainFrame::PreCreateWindow(CREATESTRUCT& cs)
{
    if (!CFrameWndEx::PreCreateWindow(cs)) return FALSE;
    return TRUE;
}

BOOL CMainFrame::LoadFrame(UINT nIDResource, DWORD dwDefaultStyle, CWnd* pParentWnd, CCreateContext* pContext)
{
    if (!CFrameWndEx::LoadFrame(nIDResource, dwDefaultStyle, pParentWnd, pContext)) return FALSE;

    CString s; VERIFY(s.LoadString(IDS_TOOLBAR_CUSTOMIZE));
    for (int i = 0; i < 10; ++i) {
        if (CMFCToolBar* t = GetUserToolBarByIndex(i)) {
            t->EnableCustomizeButton(TRUE, ID_VIEW_CUSTOMIZE, s);
        }
    }
    return TRUE;
}

void CMainFrame::OnViewCustomize()
{
    auto* p = new CMFCToolBarsCustomizeDialog(this, TRUE /* メニューをスキャン */);
    p->EnableUserDefinedToolbars();
    p->Create();
}

LRESULT CMainFrame::OnToolbarCreateNew(WPARAM wp, LPARAM lp)
{
    LRESULT r = CFrameWndEx::OnToolbarCreateNew(wp, lp);
    if (r == 0) return 0;
    CMFCToolBar* pTB = (CMFCToolBar*)r; ASSERT_VALID(pTB);
    CString s; VERIFY(s.LoadString(IDS_TOOLBAR_CUSTOMIZE));
    pTB->EnableCustomizeButton(TRUE, ID_VIEW_CUSTOMIZE, s);
    return r;
}

void CMainFrame::OnApplicationLook(UINT id)
{
    CWaitCursor wait;
    theApp.m_nAppLook = id;

    switch (theApp.m_nAppLook)
    {
    case ID_VIEW_APPLOOK_WIN_2000:
        CMFCVisualManager::SetDefaultManager(RUNTIME_CLASS(CMFCVisualManager)); break;
    case ID_VIEW_APPLOOK_OFF_XP:
        CMFCVisualManager::SetDefaultManager(RUNTIME_CLASS(CMFCVisualManagerOfficeXP)); break;
    case ID_VIEW_APPLOOK_WIN_XP:
        CMFCVisualManagerWindows::m_b3DTabsXPTheme = TRUE;
        CMFCVisualManager::SetDefaultManager(RUNTIME_CLASS(CMFCVisualManagerWindows)); break;
    case ID_VIEW_APPLOOK_OFF_2003:
        CMFCVisualManager::SetDefaultManager(RUNTIME_CLASS(CMFCVisualManagerOffice2003));
        CDockingManager::SetDockingMode(DT_SMART); break;
    case ID_VIEW_APPLOOK_VS_2005:
        CMFCVisualManager::SetDefaultManager(RUNTIME_CLASS(CMFCVisualManagerVS2005));
        CDockingManager::SetDockingMode(DT_SMART); break;
    case ID_VIEW_APPLOOK_VS_2008:
        CMFCVisualManager::SetDefaultManager(RUNTIME_CLASS(CMFCVisualManagerVS2008));
        CDockingManager::SetDockingMode(DT_SMART); break;
    case ID_VIEW_APPLOOK_WINDOWS_7:
        CMFCVisualManager::SetDefaultManager(RUNTIME_CLASS(CMFCVisualManagerWindows7));
        CDockingManager::SetDockingMode(DT_SMART); break;
    default:
        switch (theApp.m_nAppLook)
        {
        case ID_VIEW_APPLOOK_OFF_2007_BLUE:
            CMFCVisualManagerOffice2007::SetStyle(CMFCVisualManagerOffice2007::Office2007_LunaBlue); break;
        case ID_VIEW_APPLOOK_OFF_2007_BLACK:
            CMFCVisualManagerOffice2007::SetStyle(CMFCVisualManagerOffice2007::Office2007_ObsidianBlack); break;
        case ID_VIEW_APPLOOK_OFF_2007_SILVER:
            CMFCVisualManagerOffice2007::SetStyle(CMFCVisualManagerOffice2007::Office2007_Silver); break;
        case ID_VIEW_APPLOOK_OFF_2007_AQUA:
            CMFCVisualManagerOffice2007::SetStyle(CMFCVisualManagerOffice2007::Office2007_Aqua); break;
        }
        CMFCVisualManager::SetDefaultManager(RUNTIME_CLASS(CMFCVisualManagerOffice2007));
        CDockingManager::SetDockingMode(DT_SMART);
    }

    m_wndOutput.UpdateFonts();
    RedrawWindow(nullptr, nullptr, RDW_ALLCHILDREN | RDW_INVALIDATE | RDW_UPDATENOW | RDW_FRAME | RDW_ERASE);
    theApp.WriteInt(_T("ApplicationLook"), theApp.m_nAppLook);
}

void CMainFrame::OnUpdateApplicationLook(CCmdUI* pCmdUI)
{
    pCmdUI->SetRadio(theApp.m_nAppLook == pCmdUI->m_nID);
}

void CMainFrame::OnSettingChange(UINT uFlags, LPCTSTR lpszSection)
{
    CFrameWndEx::OnSettingChange(uFlags, lpszSection);
    m_wndOutput.UpdateFonts();
}

void CMainFrame::OnTimer(UINT_PTR nIDEvent)
{
    // NO-STATUS化に伴い何もしない
    CFrameWndEx::OnTimer(nIDEvent);
}

BOOL CMainFrame::CreateDockingWindows()
{
    CString s;

    VERIFY(s.LoadString(IDS_CLASS_VIEW));
    if (!m_wndClassView.Create(s, this, CRect(0, 0, 200, 200), TRUE, ID_VIEW_CLASSVIEW,
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | CBRS_LEFT | CBRS_FLOAT_MULTI))
        return FALSE;

    VERIFY(s.LoadString(IDS_FILE_VIEW));
    if (!m_wndFileView.Create(s, this, CRect(0, 0, 200, 200), TRUE, ID_VIEW_FILEVIEW,
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | CBRS_LEFT | CBRS_FLOAT_MULTI))
        return FALSE;

    VERIFY(s.LoadString(IDS_OUTPUT_WND));
    if (!m_wndOutput.Create(s, this, CRect(0, 0, 100, 100), TRUE, ID_VIEW_OUTPUTWND,
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | CBRS_BOTTOM | CBRS_FLOAT_MULTI))
        return FALSE;

    VERIFY(s.LoadString(IDS_PROPERTIES_WND));
    if (!m_wndProperties.Create(s, this, CRect(0, 0, 200, 200), TRUE, ID_VIEW_PROPERTIESWND,
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | CBRS_RIGHT | CBRS_FLOAT_MULTI))
        return FALSE;

    SetDockingWindowIcons(theApp.m_bHiColorIcons);
    return TRUE;
}


void CMainFrame::SetDockingWindowIcons(BOOL bHiColorIcons)
{
    HICON h;

    h = (HICON)::LoadImage(::AfxGetResourceHandle(), MAKEINTRESOURCE(bHiColorIcons ? IDI_FILE_VIEW_HC : IDI_FILE_VIEW),
        IMAGE_ICON, ::GetSystemMetrics(SM_CXSMICON), ::GetSystemMetrics(SM_CYSMICON), 0);
    m_wndFileView.SetIcon(h, FALSE);

    h = (HICON)::LoadImage(::AfxGetResourceHandle(), MAKEINTRESOURCE(bHiColorIcons ? IDI_CLASS_VIEW_HC : IDI_CLASS_VIEW),
        IMAGE_ICON, ::GetSystemMetrics(SM_CXSMICON), ::GetSystemMetrics(SM_CYSMICON), 0);
    m_wndClassView.SetIcon(h, FALSE);

    h = (HICON)::LoadImage(::AfxGetResourceHandle(), MAKEINTRESOURCE(bHiColorIcons ? IDI_OUTPUT_WND_HC : IDI_OUTPUT_WND),
        IMAGE_ICON, ::GetSystemMetrics(SM_CXSMICON), ::GetSystemMetrics(SM_CYSMICON), 0);
    m_wndOutput.SetIcon(h, FALSE);

    h = (HICON)::LoadImage(::AfxGetResourceHandle(), MAKEINTRESOURCE(bHiColorIcons ? IDI_PROPERTIES_WND_HC : IDI_PROPERTIES_WND),
        IMAGE_ICON, ::GetSystemMetrics(SM_CXSMICON), ::GetSystemMetrics(SM_CYSMICON), 0);
    m_wndProperties.SetIcon(h, FALSE);
}

#ifdef _DEBUG
void CMainFrame::AssertValid() const { CFrameWndEx::AssertValid(); }
void CMainFrame::Dump(CDumpContext& dc) const { CFrameWndEx::Dump(dc); }
#endif
