// MainFrm.cpp : CMainFrame クラスの実装
//

#include "pch.h"
#include "framework.h"
#include "PE250925.h"

#include "motion/ArduinoComm_CSV.h"
#include "SerialLogHelper.h"
#include "MotionMessages.h"

#include <mmsystem.h>
#include <filesystem>
#include <vector>
#include <string>
#include <deque>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <thread>

#pragma comment(lib, "winmm.lib")

#include "PE250925View.h"
#include "PE250925Doc.h"
#include <atlconv.h>

#include "MainFrm.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

// ====== Aurora/Camera/Grid 追加ヘッダ ======
#include "motion/GridProgram.h"
#include "vision/CaptureEbusJAI.h"
#include "vision/InspectAurora.h"

// ====== ヘルパ（EXE直下 VOICEVOX/ のWAVを使う） ======
static CString GetExeDir()
{
    wchar_t buf[MAX_PATH]{}; ::GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (wchar_t* last = wcsrchr(buf, L'\\')) *last = L'\0';
    return CString(buf);
}
static bool FileExists(const CString& path)
{
    try { return std::filesystem::exists(std::wstring(path)); }
    catch (...) { return false; }
}

// 簡易CSV分割（クォート無し前提）
static std::vector<CString> SplitCSV(const CString& s)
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

// ---- 非同期ランの前方宣言（この翻訳単位に1回だけ）----
static bool ParseAndDispatchCsv(CMainFrame* self, const std::wstring& line);
static void StartInspectionRun(CMainFrame* self);
static void StopInspectionRun();
// ★ 送信ログ用（StartInspectionRun から呼ぶため前方宣言が必要）
static void PostColoredLog(CMainFrame* self, COLORREF col, const CString& msg);

// ====== 無名名前空間（非同期検査ランの共有資源） ======
namespace {
    std::atomic<bool> g_isRunning{ false };
    std::atomic<bool> g_stop{ false };

    CaptureEbusJAI g_cap;        // eBUS + JAI（GOX-2402M-PGE）
    AuroraInspect  g_ins;        // AIL 検査（スタブ→実装に差し替え）

    struct FrameItem { ImageGray img; int col = 0; int row = 0; std::wstring tag; };
    std::deque<FrameItem> g_q;         // 検査キュー
    std::mutex g_mx;
    std::condition_variable g_cv;

    std::thread g_threadRun;           // 走査スレッド
    std::thread g_threadInspect;       // 検査スレッド
}

// CMainFrame
IMPLEMENT_DYNCREATE(CMainFrame, CFrameWndEx)

const int  iMaxUserToolbars = 10;
const UINT uiFirstUserToolBarId = AFX_IDW_CONTROLBAR_FIRST + 40;
const UINT uiLastUserToolBarId = uiFirstUserToolBarId + iMaxUserToolbars - 1;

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

static UINT indicators[] =
{
    ID_SEPARATOR,       // 0: ステータス要約
    ID_SEPARATOR,       // 1: 音声 ON/OFF 表示
    ID_INDICATOR_CAPS,
    ID_INDICATOR_NUM,
    ID_INDICATOR_SCRL,
};

CMainFrame::CMainFrame() noexcept
    : m_mute(false), m_state(0), m_err(0), m_pallet(0), m_work(0), m_x(0.0), m_y(0.0), m_mode(L"STOP")
{
    theApp.m_nAppLook = theApp.GetInt(_T("ApplicationLook"), ID_VIEW_APPLOOK_VS_2008);
}
CMainFrame::~CMainFrame() {}

int CMainFrame::OnCreate(LPCREATESTRUCT lpCreateStruct)
{
    if (CFrameWndEx::OnCreate(lpCreateStruct) == -1) return -1;

    // メニュー/ツールバー
    if (!m_wndMenuBar.Create(this)) { TRACE0("メニュー バー作成失敗\n"); return -1; }
    m_wndMenuBar.SetPaneStyle(m_wndMenuBar.GetPaneStyle() | CBRS_SIZE_DYNAMIC | CBRS_TOOLTIPS | CBRS_FLYBY);
    CMFCPopupMenu::SetForceMenuFocus(FALSE);

    if (!m_wndToolBar.CreateEx(this, TBSTYLE_FLAT,
        WS_CHILD | WS_VISIBLE | CBRS_TOP | CBRS_GRIPPER | CBRS_TOOLTIPS | CBRS_FLYBY | CBRS_SIZE_DYNAMIC) ||
        !m_wndToolBar.LoadToolBar(theApp.m_bHiColorIcons ? IDR_MAINFRAME_256 : IDR_MAINFRAME)) {
        TRACE0("ツールバー作成失敗\n"); return -1;
    }

    CString strToolBarName; strToolBarName.LoadString(IDS_TOOLBAR_STANDARD);
    m_wndToolBar.SetWindowText(strToolBarName);

    CString strCustomize; strCustomize.LoadString(IDS_TOOLBAR_CUSTOMIZE);
    m_wndToolBar.EnableCustomizeButton(TRUE, ID_VIEW_CUSTOMIZE, strCustomize);

    // ドッキング設定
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
    // 左ペインを伸縮にして初期テキストを入れておく
    m_wndStatusBar.SetPaneInfo(0, ID_SEPARATOR, SBPS_STRETCH, 0);
    m_wndStatusBar.SetPaneInfo(1, ID_SEPARATOR, 0, 0);
    m_wndStatusBar.SetPaneText(0, L"Ready");
    m_wndStatusBar.SetPaneText(1, L"音声: ON(🔊)");

    CMFCToolBar::AddToolBarForImageCollection(IDR_MENU_IMAGES, theApp.m_bHiColorIcons ? IDB_MENU_IMAGES_24 : 0);

    // 既存ドッキングウィンドウ
    if (!CreateDockingWindows()) { TRACE0("ドッキング ウィンドウ作成失敗\n"); return -1; }
    m_wndFileView.EnableDocking(CBRS_ALIGN_ANY);
    m_wndClassView.EnableDocking(CBRS_ALIGN_ANY);
    DockPane(&m_wndFileView);
    { CDockablePane* tab = nullptr; m_wndClassView.AttachToTabWnd(&m_wndFileView, DM_SHOW, TRUE, &tab); }
    m_wndOutput.EnableDocking(CBRS_ALIGN_ANY);     DockPane(&m_wndOutput);
    m_wndProperties.EnableDocking(CBRS_ALIGN_ANY); DockPane(&m_wndProperties);

    OnApplicationLook(theApp.m_nAppLook);
    EnablePaneMenu(TRUE, ID_VIEW_CUSTOMIZE, strCustomize, ID_VIEW_TOOLBAR);
    CMFCToolBar::EnableQuickCustomization();

    if (CMFCToolBar::GetUserImages() == nullptr) {
        if (m_UserImages.Load(_T(".\\UserImages.bmp"))) CMFCToolBar::SetUserImages(&m_UserImages);
    }

    // --- VOICEVOX（EXE直下）から WAV パスを組み立て ---
    const CString base = [] {
        wchar_t buf[MAX_PATH]{}; ::GetModuleFileNameW(nullptr, buf, MAX_PATH);
        if (wchar_t* last = wcsrchr(buf, L'\\')) *last = L'\0';
        return CString(buf) + L"\\VOICEVOX\\";
        }();
    auto join = [&](const wchar_t* name) -> CString {
        CString p = base + name;
        try {
            if (!std::filesystem::exists(std::wstring(p))) {
                CString w; w.Format(L"[WARN] 音声ファイルが見つかりません: %s", p.GetString()); TRACE(L"%s\n", w.GetString());
            }
        }
        catch (...) {}
        return p;
        };
    m_wavRun = join(L"運転を開始します！.wav");
    m_wavEstop = join(L"緊急停止します.wav");
    m_wavErr = join(L"異常が発生しました！.wav");
    m_wavComplete = join(L"検査が終了しました.wav");

    // 音声ステータス ペイン(1) 初期表示
    m_wndStatusBar.SetPaneText(1, L"音声: ON(🔊)");

    // 1行エディット(非表示で作っておく)
    {
        DWORD st = WS_CHILD | WS_BORDER | ES_LEFT | ES_AUTOHSCROLL;
        BOOL ok = m_cmdEdit.Create(st, CRect(0, 0, 0, 0), this, 0xF100);
        if (!ok) { TRACE(L"[ERR] m_cmdEdit.Create failed\n"); return -1; }

        // フォント：StatusBar が出来ていればそれを流用。なければ既定フォント。
        CFont* pSBFont = nullptr;
        if (::IsWindow(m_wndStatusBar.GetSafeHwnd())) {
            pSBFont = m_wndStatusBar.GetFont();
        }
        if (pSBFont && pSBFont->GetSafeHandle() != NULL) {
            m_cmdEdit.SetFont(pSBFont);
        }
        else {
            HFONT hGui = (HFONT)::GetStockObject(DEFAULT_GUI_FONT);
            if (hGui) m_cmdEdit.SendMessage(WM_SETFONT, (WPARAM)hGui, FALSE);
        }
    }

    // ★ Ctrl+L ホットキー登録（簡易コマンド欄の表示/非表示）
    ::RegisterHotKey(m_hWnd, 7, MOD_CONTROL, 'L');

    // ★ Serial ペインを作成して左側にドッキング
    const UINT ID_VIEW_SERIALPANE = 12345; // かぶらないID
    if (!m_wndSerial.Create(L"Serial", this, CRect(0, 0, 320, 220), TRUE, ID_VIEW_SERIALPANE,
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | CBRS_LEFT))
        return -1;

    m_wndSerial.EnableDocking(CBRS_ALIGN_ANY);
    DockPane(&m_wndSerial);

    return 0;
}

BOOL CMainFrame::PreCreateWindow(CREATESTRUCT& cs)
{
    if (!CFrameWndEx::PreCreateWindow(cs)) return FALSE;
    return TRUE;
}

BOOL CMainFrame::CreateDockingWindows()
{
    CString s;

    s.LoadString(IDS_CLASS_VIEW);
    if (!m_wndClassView.Create(s, this, CRect(0, 0, 200, 200), TRUE, ID_VIEW_CLASSVIEW,
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | CBRS_LEFT | CBRS_FLOAT_MULTI)) return FALSE;

    s.LoadString(IDS_FILE_VIEW);
    if (!m_wndFileView.Create(s, this, CRect(0, 0, 200, 200), TRUE, ID_VIEW_FILEVIEW,
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | CBRS_LEFT | CBRS_FLOAT_MULTI)) return FALSE;

    s.LoadString(IDS_OUTPUT_WND);
    if (!m_wndOutput.Create(s, this, CRect(0, 0, 100, 100), TRUE, ID_VIEW_OUTPUTWND,
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | CBRS_BOTTOM | CBRS_FLOAT_MULTI)) return FALSE;

    s.LoadString(IDS_PROPERTIES_WND);
    if (!m_wndProperties.Create(s, this, CRect(0, 0, 200, 200), TRUE, ID_VIEW_PROPERTIESWND,
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | CBRS_RIGHT | CBRS_FLOAT_MULTI)) return FALSE;

    SetDockingWindowIcons(theApp.m_bHiColorIcons);
    return TRUE;
}

void CMainFrame::SetDockingWindowIcons(BOOL hi)
{
    HICON h;
    h = (HICON)::LoadImage(::AfxGetResourceHandle(), MAKEINTRESOURCE(hi ? IDI_FILE_VIEW_HC : IDI_FILE_VIEW),
        IMAGE_ICON, ::GetSystemMetrics(SM_CXSMICON), ::GetSystemMetrics(SM_CYSMICON), 0);
    m_wndFileView.SetIcon(h, FALSE);
    h = (HICON)::LoadImage(::AfxGetResourceHandle(), MAKEINTRESOURCE(hi ? IDI_CLASS_VIEW_HC : IDI_CLASS_VIEW),
        IMAGE_ICON, ::GetSystemMetrics(SM_CXSMICON), ::GetSystemMetrics(SM_CYSMICON), 0);
    m_wndClassView.SetIcon(h, FALSE);
    h = (HICON)::LoadImage(::AfxGetResourceHandle(), MAKEINTRESOURCE(hi ? IDI_OUTPUT_WND_HC : IDI_OUTPUT_WND),
        IMAGE_ICON, ::GetSystemMetrics(SM_CXSMICON), ::GetSystemMetrics(SM_CYSMICON), 0);
    m_wndOutput.SetIcon(h, FALSE);
    h = (HICON)::LoadImage(::AfxGetResourceHandle(), MAKEINTRESOURCE(hi ? IDI_PROPERTIES_WND_HC : IDI_PROPERTIES_WND),
        IMAGE_ICON, ::GetSystemMetrics(SM_CXSMICON), ::GetSystemMetrics(SM_CYSMICON), 0);
    m_wndProperties.SetIcon(h, FALSE);
}

// 診断
#ifdef _DEBUG
void CMainFrame::AssertValid() const { CFrameWndEx::AssertValid(); }
void CMainFrame::Dump(CDumpContext& dc) const { CFrameWndEx::Dump(dc); }
#endif

// ==== Motion CSV 実装 ====

// F9ミュート + 入力欄 Enter/Esc
BOOL CMainFrame::PreTranslateMessage(MSG* pMsg)
{
    if (pMsg->message == WM_KEYDOWN && pMsg->wParam == VK_F9) {
        OnToggleMute(); return TRUE;
    }
    if (m_cmdVisible && pMsg->hwnd == m_cmdEdit.m_hWnd && pMsg->message == WM_KEYDOWN) {
        if (pMsg->wParam == VK_RETURN) {
            CString s; m_cmdEdit.GetWindowText(s); s.Trim();
            ExecCommandLine(s); m_cmdEdit.SetWindowText(L""); return TRUE;
        }
        if (pMsg->wParam == VK_ESCAPE) { ShowCmdEdit(FALSE); return TRUE; }
    }
    return CFrameWndEx::PreTranslateMessage(pMsg);
}

void CMainFrame::OnSerialConnect() {
    // ★ 実機の COM 番号に合わせて
    if (!m_comm.Open(L"COM5", 115200, m_hWnd)) {
        AfxMessageBox(L"シリアル接続に失敗しました");
    }
    else {
        SetMessageText(L"Serial OPEN");
        m_comm.StartStatusPolling(250); // 250ms で GET,STATUS
    }
}
void CMainFrame::OnSerialDisconnect() {
    m_comm.StopStatusPolling(); m_comm.Close(); SetMessageText(L"Serial CLOSE");
}

void CMainFrame::OnCmdHome() { m_comm.AsyncHome(); }
void CMainFrame::OnCmdMove2() { m_comm.AsyncMove2(100.0, 50.0); } // 動作確認用
void CMainFrame::OnCmdStop() { m_comm.AsyncStop(); }
void CMainFrame::OnCmdReset() { m_comm.AsyncReset(); }
void CMainFrame::OnModeRun() { m_comm.AsyncModeRun(); }
void CMainFrame::OnModeStop() { m_comm.AsyncModeStop(); }

void CMainFrame::OnToggleMute() {
    m_mute = !m_mute;
    m_wndStatusBar.SetPaneText(1, m_mute ? L"音声: OFF(🔇)" : L"音声: ON(🔊)");
}

LRESULT CMainFrame::OnSerialLine(WPARAM, LPARAM lp)
{
    std::unique_ptr<CString> p((CString*)lp); if (!p) return 0;
    CString line = *p; line.Trim();

    // Doc に通知して View を更新
    if (auto* v = DYNAMIC_DOWNCAST(CPE250925View, GetActiveView())) {
        if (auto* doc = v->GetDocument()) {
            CStringA a(line);
            doc->OnSerialLine(std::string(a));
        }
    }

    // STATUSは先に反映
    if (ParseStatusLine(line)) { SetMessageText(line); return 0; }

    // --- ここからイベント系（UIが音も担当）---
    // 優先度: ESTOP > ERR > RUN > COMPLETE
    if (line == L"ESTOP" || line == L"EVENT,ESTOP") {
        PlayWavIf(m_wavEstop);                  // 🔊 非常停止
        SetMessageText(line);
        StopInspectionRun();                    // ★ 非同期検査停止
        return 0;
    }
    if (line.Left(4) == L"ERR,") {
        PlayWavIf(m_wavErr);                    // 🔊 異常
        SetMessageText(line);
        return 0;
    }
    if (line == L"EVENT,MODE,RUN") {
        PlayWavIf(m_wavRun);                    // 🔊 運転を開始します！
        SetMessageText(line);
        StartInspectionRun(this);               // ★ 非同期検査開始
        return 0;
    }
    if (line == L"DONE,COMPLETE") {
        PlayWavIf(m_wavComplete);               // 🔊 検査が終了しました
        SetMessageText(line);
        return 0;
    }

    // ボタン
    if (line == L"EVENT,BTN,HOME" || line == L"EVENT,HOME_BTN") {
        m_comm.AsyncHome(); SetMessageText(L"HOMEボタン検出 → HOME送信"); return 0;
    }
    if (line == L"EVENT,BTN,START") {
        m_comm.AsyncModeRun(); SetMessageText(L"STARTボタン検出 → MODE,RUN送信"); return 0;
    }

    SetMessageText(line);
    return 0;
}

LRESULT CMainFrame::OnReqDone(WPARAM, LPARAM lp)
{
    std::unique_ptr<CString> p((CString*)lp); if (!p) return 0;
    CString s = *p; s.Trim();

    if (s.Left(7) == L"STATUS,") { ParseStatusLine(s); SetMessageText(s); }
    else if (s == L"OK") { SetMessageText(L"OK"); }
    else if (s.Left(4) == L"ERR,") { PlayWavIf(m_wavErr); SetMessageText(s); }
    else { SetMessageText(s); }
    return 0;
}

void CMainFrame::PlayWavIf(const CString& path)
{
    if (m_mute) return;
    if (!path.IsEmpty()) PlaySound(path, nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
}

void CMainFrame::UpdateStatusBar()
{
    static const wchar_t* JP[] = { L"待機", L"準備完了", L"運転中", L"検査完了", L"異常", L"非常停止" };
    CString s; s.Format(L"STATE:%d(%s) MODE:%s ERR:%d  X=%.3f Y=%.3f  P=%d W=%d",
        m_state, (m_state >= 0 && m_state <= 5 ? JP[m_state] : L"?"),
        m_mode.GetString(), m_err, m_x, m_y, m_pallet, m_work);
    m_wndStatusBar.SetPaneText(0, s);
}

static bool FindKV(const CString& line, const CString& key, CString& out)
{
    int pos = 0;
    while (true) {
        int comma = line.Find(L',', pos);
        CString tok = (comma < 0) ? line.Mid(pos) : line.Mid(pos, comma - pos);
        int eq = tok.Find(L'=');
        if (eq > 0) {
            CString k = tok.Left(eq), v = tok.Mid(eq + 1);
            k.Trim(); v.Trim();
            if (k.CompareNoCase(key) == 0) { out = v; return true; }
        }
        if (comma < 0) break;
        pos = comma + 1;
    }
    return false;
}

bool CMainFrame::ParseStatusLine(const CString& line)
{
    if (line.Left(7) != L"STATUS,") return false;
    CString v;
    if (FindKV(line, L"STATE", v)) m_state = _wtoi(v);
    if (FindKV(line, L"MODE", v))  m_mode = v;
    if (FindKV(line, L"ERR", v))   m_err = _wtoi(v);
    if (FindKV(line, L"X", v))     m_x = _wtof(v);
    if (FindKV(line, L"Y", v))     m_y = _wtof(v);
    if (FindKV(line, L"PALLET", v))m_pallet = _wtoi(v);
    if (FindKV(line, L"WORK", v))  m_work = _wtoi(v);
    UpdateStatusBar();
    return true;
}

// ===== 簡易コンソール =====
void CMainFrame::ShowCmdEdit(BOOL on)
{
    m_cmdVisible = on;
    if (on) {
        CRect rcClient; GetClientRect(&rcClient);

        CRect rcSB;
        if (::IsWindow(m_wndStatusBar.GetSafeHwnd())) {
            m_wndStatusBar.GetWindowRect(&rcSB);
            ScreenToClient(&rcSB);
        }
        else {
            rcSB = CRect(0, rcClient.bottom, rcClient.right, rcClient.bottom);
        }

        const int h = 22; // 入力欄の高さ
        m_cmdEdit.SetWindowPos(nullptr, rcClient.left, rcSB.top - h,
            rcClient.Width(), h, SWP_SHOWWINDOW);
        m_cmdEdit.SetWindowText(L"");
        m_cmdEdit.BringWindowToTop();
        m_cmdEdit.SetFocus();
        SetMessageText(
            L"[CMD] Enterで送信。例: HOME / MODE,RUN / RESET / STOP / MOVE_ABS,X,100 / "
            L"MOVE2_ABS,100,50 / SIM,STATUS,TOGGLE / SIM,EVENT,ESTOP / SIM,ESTOP");
    }
    else {
        m_cmdEdit.ShowWindow(SW_HIDE);
    }
}

void CMainFrame::OnHotKey(UINT id, UINT, UINT)
{
    if (id == 7) { ShowCmdEdit(!m_cmdVisible); return; }  // Ctrl+L
    CFrameWndEx::OnHotKey(id, 0, 0);
}

// 入力コマンド実行
void CMainFrame::ExecCommandLine(const CString& line)
{
    if (line.IsEmpty()) return;

    // SIM,～ は受信注入 or 特別処理
    if (line.Left(4).CompareNoCase(L"SIM,") == 0) {
        CString rest = line.Mid(4);
        if (rest.CompareNoCase(L"STATUS,TOGGLE") == 0) { Sim_ToggleStatusTimer(); return; }
        Sim_PostLine(rest); return;
    }

    // 標準コマンド（実機が無い場合は送っても応答は来ない想定）
    auto tok = SplitCSV(line); if (tok.empty()) return;
    auto eq = [&](LPCWSTR a, LPCWSTR b) { return _wcsicmp(a, b) == 0; };

    if (eq(tok[0], L"HOME")) { OnCmdHome(); return; }

    // GET,STATUS は実機なしでも見たいので擬似STATUSを1発流す
    if (eq(tok[0], L"GET") && tok.size() >= 2 && eq(tok[1], L"STATUS")) {
        CString s; s.Format(L"STATUS,STATE=%d,MODE=%s,ERR=%d,X=%.3f,Y=%.3f,PALLET=%d,WORK=%d",
            m_state, m_mode.GetString(), m_err, m_x, m_y, m_pallet, m_work);
        Sim_PostLine(s); return;
    }

    if (eq(tok[0], L"MODE") && tok.size() >= 2) {
        if (eq(tok[1], L"RUN")) { OnModeRun();  return; }
        if (eq(tok[1], L"STOP")) { OnModeStop(); return; }
    }
    if (eq(tok[0], L"RESET")) { OnCmdReset(); return; }
    if (eq(tok[0], L"STOP")) { OnCmdStop();  return; }

    if (eq(tok[0], L"MOVE_ABS") && tok.size() >= 3) {
        if (eq(tok[1], L"X")) { m_comm.AsyncMoveX(_wtof(tok[2])); return; }
        if (eq(tok[1], L"Y")) { m_comm.AsyncMoveY(_wtof(tok[2])); return; }
    }
    if (eq(tok[0], L"MOVE2_ABS") && tok.size() >= 3) {
        m_comm.AsyncMove2(_wtof(tok[1]), _wtof(tok[2])); return;
    }

    SetMessageText(L"[CMD] 未対応コマンド: " + line);
}

// 受信の擬似注入
void CMainFrame::Sim_PostLine(LPCWSTR s)
{
    auto p = new CString(s);
    PostMessage(WM_APP_SERIAL_LINE, 0, (LPARAM)p);

    // Doc にも送ってビュー更新
    if (auto* v = DYNAMIC_DOWNCAST(CPE250925View, GetActiveView())) {
        if (auto* doc = v->GetDocument()) {
            CStringA a(s);
            doc->OnSerialLine(std::string(a));
        }
    }
}

// 500msごとに擬似STATUSを流すトグル
void CMainFrame::Sim_ToggleStatusTimer()
{
    static UINT_PTR s_timer = 0;
    if (s_timer) { KillTimer(s_timer); s_timer = 0; SetMessageText(L"[SIM] STATUS: OFF"); return; }
    s_timer = SetTimer(9001, 500, nullptr);
    SetMessageText(L"[SIM] STATUS: ON (500ms)");
}

// タイマーハンドラ（擬似STATUS生成）
void CMainFrame::OnTimer(UINT_PTR id)
{
    if (id == 9001) {
        // 適当に値を揺らす
        m_x += 0.1; if (m_x > 200) m_x = 0;
        m_y += 0.2; if (m_y > 100) m_y = 0;
        if (++m_work > 10) { m_work = 1; if (++m_pallet > 10) m_pallet = 1; }

        CString s;
        s.Format(L"STATUS,STATE=2,MODE=RUN,ERR=0,X=%.3f,Y=%.3f,PALLET=%d,WORK=%d", m_x, m_y, m_pallet, m_work);
        Sim_PostLine(s); return;
    }
    CFrameWndEx::OnTimer(id);
}

// カスタマイズ関連
void CMainFrame::OnViewCustomize()
{
    auto* p = new CMFCToolBarsCustomizeDialog(this, TRUE /* メニューをスキャン */);
    p->EnableUserDefinedToolbars(); p->Create();
}
LRESULT CMainFrame::OnToolbarCreateNew(WPARAM wp, LPARAM lp)
{
    LRESULT r = CFrameWndEx::OnToolbarCreateNew(wp, lp); if (r == 0) return 0;
    CMFCToolBar* pTB = (CMFCToolBar*)r; ASSERT_VALID(pTB);
    CString s; BOOL b = s.LoadString(IDS_TOOLBAR_CUSTOMIZE); ASSERT(b);
    (void)b;
    pTB->EnableCustomizeButton(TRUE, ID_VIEW_CUSTOMIZE, s); return r;
}
void CMainFrame::OnApplicationLook(UINT id)
{
    CWaitCursor wait; theApp.m_nAppLook = id;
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
void CMainFrame::OnUpdateApplicationLook(CCmdUI* p) { p->SetRadio(theApp.m_nAppLook == p->m_nID); }

BOOL CMainFrame::LoadFrame(UINT nIDResource, DWORD dwDefaultStyle, CWnd* pParentWnd, CCreateContext* pContext)
{
    if (!CFrameWndEx::LoadFrame(nIDResource, dwDefaultStyle, pParentWnd, pContext)) return FALSE;
    CString s; BOOL b = s.LoadString(IDS_TOOLBAR_CUSTOMIZE); ASSERT(b);
    (void)b;
    for (int i = 0; i < iMaxUserToolbars; ++i) if (CMFCToolBar* t = GetUserToolBarByIndex(i))
        t->EnableCustomizeButton(TRUE, ID_VIEW_CUSTOMIZE, s);
    return TRUE;
}
void CMainFrame::OnSettingChange(UINT uFlags, LPCTSTR lpszSection)
{
    CFrameWndEx::OnSettingChange(uFlags, lpszSection); m_wndOutput.UpdateFonts();
}

// ★ 色付きログを受け取る（SerialLogHelper から Post される）
LRESULT CMainFrame::OnAppendLog(WPARAM wParam, LPARAM lParam)
{
    // wParam: COLORREF, lParam: new CString*(メッセージ)
    std::unique_ptr<CString> p((CString*)lParam);
    if (!p) return 0;
    const COLORREF col = static_cast<COLORREF>(wParam);
    const CString  msg = *p;

    // 1) ステータスバー（左ペイン）に表示
    m_wndStatusBar.SetPaneText(0, msg);

    // 2) Output ペインの Serial タブへ色付きで追記（公開API）
    m_wndOutput.SerialLog(_T("LOG"), msg, col);

    return 0;
}

// --- 終了 ---
void CMainFrame::OnDestroy()
{
    CFrameWndEx::OnDestroy();
    StopInspectionRun();               // ★ スレッド合流＆カメラ停止
    UnregisterHotKey(m_hWnd, 7);
    m_comm.Close();
}

// ================= 非同期検査ランの実装 =================
static bool ParseAndDispatchCsv(CMainFrame* self, const std::wstring& line)
{
    // 今回使うのは MOVE2_ABS,x,y のみ（必要ならHOME/STOP等も対応）
    // 書式: MOVE2_ABS,<x>,<y>
    if (line.rfind(L"MOVE2_ABS", 0) == 0) {
        // 簡易CSV分割
        std::vector<std::wstring> tok; tok.reserve(3);
        size_t pos = 0;
        while (pos <= line.size()) {
            size_t comma = line.find(L',', pos);
            if (comma == std::wstring::npos) { tok.emplace_back(line.substr(pos)); break; }
            tok.emplace_back(line.substr(pos, comma - pos)); pos = comma + 1;
        }
        if (tok.size() >= 3) {
            double x = _wtof(tok[1].c_str());
            double y = _wtof(tok[2].c_str());
            self->m_comm.AsyncMove2(x, y);
            return true;
        }
    }
    return false;
}

static void InspectorThreadProc()
{
    while (!g_stop) {
        FrameItem item;
        {
            std::unique_lock<std::mutex> lk(g_mx);
            g_cv.wait(lk, [] { return g_stop || !g_q.empty(); });
            if (g_stop && g_q.empty()) break;
            item = std::move(g_q.front()); g_q.pop_front();
        }
        // AIL 検査（UIは触らない）
        if (item.tag == L"QR") {
            auto r = g_ins.inspectQR_Mono8(item.img.data.data(), item.img.width, item.img.height, item.img.stride);
            (void)r;
        }
        else {
            auto r = g_ins.inspectSensor_Mono8(item.img.data.data(), item.img.width, item.img.height, item.img.stride, item.col, item.row);
            (void)r;
        }
    }
}

static InspectionResult CaptureAndQueue(int col, int row, const wchar_t* tag)
{
    ImageGray img;
    if (!g_cap.grab(img, 1200)) {
        return { false, 0.0, L"capture timeout" };
    }
    {
        std::unique_lock<std::mutex> lk(g_mx);
        constexpr size_t MAX_Q = 60;
        if (g_q.size() >= MAX_Q) g_q.pop_front();
        g_q.push_back(FrameItem{ std::move(img), col, row, tag });
    }
    g_cv.notify_one();
    return { true, 0.0, L"queued" };
}

static void StartInspectionRun(CMainFrame* self)
{
    if (g_isRunning.exchange(true)) return; // 二重起動防止
    g_stop = false;

    // 1) カメラ初期化（IP/露光は環境値に合わせて）
    if (!g_cap.init(L"172.16.180.230", /*exposure_us*/ 8000.0, /*gain_db*/ 0.0, /*buffers*/ 20)) {
        self->SetMessageText(L"[ERR] Camera init failed");
        g_isRunning = false; return;
    }

    // 2) 検査スレッド
    g_threadInspect = std::thread(&InspectorThreadProc);

    // 3) 走査スレッド（移動→待機→撮影→即キュー→次へ）
    g_threadRun = std::thread([self] {
        RunGridProgram(
            // 送信：CSVを解釈して既存の m_comm API を叩く + 送信ログ
            [self](const std::wstring& csv) {
                // 送信ログ（青系）
                CString msg(csv.c_str());
                PostColoredLog(self, RGB(64, 128, 255), msg);

                if (!ParseAndDispatchCsv(self, csv)) {
                    // 未対応CSVは警告ログ（オレンジ系）
                    CString warn; warn.Format(L"[WARN] Unsupported CSV: %s", csv.c_str());
                    self->SetMessageText(warn);
                    PostColoredLog(self, RGB(255, 160, 64), warn);
                }
            },

            // 撮影: 受け取ったら即キュー投入（検査は別スレッド）
            [](int col, int row, const wchar_t* tag)->InspectionResult {
                return CaptureAndQueue(col, row, tag);
            }
        );
        // 走査終了 → 残件処理して止める
        g_stop = true; g_cv.notify_all();
        });
}

static void StopInspectionRun()
{
    if (!g_isRunning.exchange(false)) return;
    g_stop = true; g_cv.notify_all();

    if (g_threadRun.joinable())     g_threadRun.join();
    if (g_threadInspect.joinable()) g_threadInspect.join();

    g_cap.shutdown();
}

// 色付きログを Output ペインへポストする共通関数
static void PostColoredLog(CMainFrame* self, COLORREF col, const CString& msg)
{
    auto* p = new CString(msg);
    self->PostMessage(WM_APP_APPEND_LOG, (WPARAM)col, (LPARAM)p);
}
