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

// ====== Aurora/Camera/Sequence 追加ヘッダ ======
#include "vision/CaptureEbusJAI.h"
#include "vision/InspectAurora.h"
#include "motion/RunSequence1010.h"   // ★ 相対移動版 10×10 シーケンス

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

// ---- 非同期ランの前方宣言 ----
static void StartInspectionRun(CMainFrame* self);
static void StopInspectionRun();
// ★ 送信ログ用
static void PostColoredLog(CMainFrame* self, COLORREF col, const CString& msg);

// ====== 無名名前空間（共有資源） ======
namespace {
    std::atomic<bool> g_isRunning{ false };
    std::atomic<bool> g_stop{ false };

    // OK 応答のシーケンス番号
    std::atomic<int> g_okSeq{ 0 };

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

    // ★ デバッグ用：起動時にシリアルを STUB で自動接続
    m_comm.Open(L"STUB", 115200, m_hWnd);   // 成功すると Output に "OPEN (stub)" ログが出ます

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
        // ★ ステータスポーリングは廃止（NO-STATUS）
        // m_comm.StartStatusPolling(250);  ← 削除
    }
}
void CMainFrame::OnSerialDisconnect() {
    // m_comm.StopStatusPolling(); ← 削除
    m_comm.Close(); SetMessageText(L"Serial CLOSE");
}

void CMainFrame::OnCmdHome() { m_lastCmdTok = L"HOME";      m_comm.AsyncHome(); }
void CMainFrame::OnCmdMove2() { m_lastCmdTok = L"MOVE2";     m_comm.AsyncMove2(100.0, 50.0); } // 動作確認用
void CMainFrame::OnCmdStop() { m_lastCmdTok = L"STOP";      m_comm.AsyncStop(); }
void CMainFrame::OnCmdReset() { m_lastCmdTok = L"RESET";     m_comm.AsyncReset(); }
void CMainFrame::OnModeRun() { m_lastCmdTok = L"MODE,RUN";  m_comm.AsyncModeRun(); }
void CMainFrame::OnModeStop() { m_lastCmdTok = L"MODE,STOP"; m_comm.AsyncModeStop(); }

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

    // --- ここからイベント系（UIが音も担当）---
    // 優先度: ESTOP > ERR > OK（完了） > STATUS > その他EVENT
    if (line == L"EVENT,ESTOP") {
        PlayWavIf(m_wavEstop);                  // 🔊 非常停止
        m_mode = L"STOP"; m_state = 4;          // ERROR
        SetMessageText(line);
        UpdateStatusBar();
        StopInspectionRun();                    // ★ 非同期検査停止
        return 0;
    }
    if (line.Left(4) == L"ERR,") {
        PlayWavIf(m_wavErr);                    // 🔊 異常
        m_err = _wtoi(line.Mid(4));
        m_mode = L"STOP"; m_state = 4;          // ERROR
        SetMessageText(line);
        UpdateStatusBar();
        StopInspectionRun();
        return 0;
    }
    if (line == L"OK") {
        // 直前に送ったコマンドで分岐
        if (m_lastCmdTok == L"HOME") {
            m_state = 1;          // READY
            m_mode = L"STOP";
            SetMessageText(L"OK(HOME)");
            Sim_PostLine(L"UI,STATUS,READY");
        }
        else if (m_lastCmdTok == L"MODE,RUN") {
            m_mode = L"RUN";
            m_state = 2;          // RUN
            PlayWavIf(m_wavRun);  // 🔊 運転を開始します！
            SetMessageText(L"OK(MODE,RUN)");
            Sim_PostLine(L"UI,STATUS,RUN");
            StartInspectionRun(this);            // ★ 実行開始
        }
        else if (m_lastCmdTok == L"MODE,STOP") {
            m_mode = L"STOP";
            SetMessageText(L"OK(MODE,STOP)");
            Sim_PostLine(L"UI,STATUS,READY");
            StopInspectionRun();
        }
        else if (m_lastCmdTok == L"RESET") {
            m_state = 1; m_mode = L"STOP"; SetMessageText(L"OK(RESET)");
        }
        else if (m_lastCmdTok == L"MOVE2") {
            m_state = 2; m_mode = L"RUN"; SetMessageText(L"OK(MOVE2)");
        }
        else if (m_lastCmdTok == L"COMPLETE") {
            m_state = 3; m_mode = L"STOP"; // COMPLETE
            PlayWavIf(m_wavComplete); SetMessageText(L"OK(COMPLETE)");
            Sim_PostLine(L"UI,STATUS,COMPLETE");
        }
        else {
            SetMessageText(L"OK");
        }
        // OK シーケンス番号を進める（Run スレッドの待機解除用）
        ++g_okSeq;

        UpdateStatusBar();
        return 0;
    }

    // ★ STATUS/UI,STATUS を UI に反映
    auto eq = [&](LPCWSTR s) { return line.CompareNoCase(s) == 0; };

    if (eq(L"STATUS,READY") || eq(L"UI,STATUS,READY")) {
        m_state = 1;            // READY
        m_mode = L"STOP";
        UpdateStatusBar();
        SetMessageText(eq(L"STATUS,READY") ? L"STATUS,READY" : L"UI,STATUS,READY");
        return 0;
    }
    if (eq(L"STATUS,RUN") || eq(L"UI,STATUS,RUN")) {
        m_state = 2;            // RUN
        m_mode = L"RUN";
        UpdateStatusBar();
        SetMessageText(eq(L"STATUS,RUN") ? L"STATUS,RUN" : L"UI,STATUS,RUN");
        return 0;
    }
    if (eq(L"STATUS,COMPLETE") || eq(L"UI,STATUS,COMPLETE")) {
        m_state = 3;            // COMPLETE
        m_mode = L"STOP";
        UpdateStatusBar();
        SetMessageText(eq(L"STATUS,COMPLETE") ? L"STATUS,COMPLETE" : L"UI,STATUS,COMPLETE");
        return 0;
    }
    if (eq(L"STATUS,ESTOP") || eq(L"UI,STATUS,ESTOP")) {
        m_state = 5;            // 非常停止
        m_mode = L"STOP";
        UpdateStatusBar();
        SetMessageText(eq(L"STATUS,ESTOP") ? L"STATUS,ESTOP" : L"UI,STATUS,ESTOP");
        StopInspectionRun();
        return 0;
    }

    // ボタン（通知のみ）→ 実動作は PC からコマンド送信
    if (line == L"EVENT,HOME") {
        OnCmdHome(); SetMessageText(L"HOMEボタン検出 → HOME送信"); return 0;
    }
    if (line == L"EVENT,START") {
        OnModeRun(); SetMessageText(L"STARTボタン検出 → MODE,RUN送信"); return 0;
    }

    // その他はそのまま表示
    SetMessageText(line);
    return 0;
}

LRESULT CMainFrame::OnReqDone(WPARAM, LPARAM lp)
{
    std::unique_ptr<CString> p((CString*)lp); if (!p) return 0;
    CString s = *p; s.Trim();

    // 非同期要求の完了通知（OK/ERR,* のみ）
    if (s == L"OK") {
        SetMessageText(L"OK");
        // OnSerialLine 側で ++g_okSeq 済み（OK 本体はそこに来る想定）
    }
    else if (s.Left(4) == L"ERR,") {
        PlayWavIf(m_wavErr);
        SetMessageText(s);
    }
    else {
        SetMessageText(s);
    }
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
            L"MOVE2_ABS,100,50 / SIM,EVENT,ESTOP");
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
        // STATUS 系は廃止。SIM はそのまま受信注入のみ。
        Sim_PostLine(rest); return;
    }

    // 標準コマンド
    auto tok = SplitCSV(line); if (tok.empty()) return;
    auto eq = [&](LPCWSTR a, LPCWSTR b) { return _wcsicmp(a, b) == 0; };

    if (eq(tok[0], L"HOME")) { OnCmdHome(); return; }

    if (eq(tok[0], L"MODE") && tok.size() >= 2) {
        if (eq(tok[1], L"RUN")) { OnModeRun();  return; }
        if (eq(tok[1], L"STOP")) { OnModeStop(); return; }
    }
    if (eq(tok[0], L"RESET")) { OnCmdReset(); return; }
    if (eq(tok[0], L"STOP")) { OnCmdStop();  return; }

    if (eq(tok[0], L"MOVE_ABS") && tok.size() >= 3) {
        if (eq(tok[1], L"X")) { m_lastCmdTok = L"MOVE_X"; m_comm.AsyncMoveX(_wtof(tok[2])); return; }
        if (eq(tok[1], L"Y")) { m_lastCmdTok = L"MOVE_Y"; m_comm.AsyncMoveY(_wtof(tok[2])); return; }
    }
    if (eq(tok[0], L"MOVE2_ABS") && tok.size() >= 3) {
        m_lastCmdTok = L"MOVE2"; m_comm.AsyncMove2(_wtof(tok[1]), _wtof(tok[2])); return;
    }

    if (eq(tok[0], L"COMPLETE")) {
        m_lastCmdTok = L"COMPLETE";
        Sim_PostLine(L"OK");   // → OnSerialLine の OK 分岐( COMPLETE )へ
        return;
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

void CMainFrame::OnTimer(UINT_PTR id)
{
    // NO-STATUS化に伴い何もしない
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

// ============ 非同期検査ラン実装 ============

// OK を待つ（before から増えたら true / タイムアウト false）
static bool WaitOKSince(int before, int timeout_ms)
{
    const DWORD start = ::GetTickCount();
    while ((int)g_okSeq.load() <= before) {
        if ((int)(::GetTickCount() - start) >= timeout_ms) return false;
        ::Sleep(5);
    }
    return true;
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

    // 3) 走査スレッド（相対移動の 10×10 シーケンスを実行）
    g_threadRun = std::thread([self] {

        run1010::Callbacks cb;

        // 同時ΔX,ΔY の相対移動
        cb.moveDXY = [self](double dx, double dy, const wchar_t* label) -> bool {
            CString log; log.Format(L"MOVE2_REL,%.3f,%.3f (%s)", dx, dy, label ? label : L"");
            PostColoredLog(self, RGB(64, 128, 255), log);
            int before = g_okSeq.load();
            self->m_lastCmdTok = L"MOVE2";
            self->m_comm.AsyncMove2(dx, dy);               // ← ファーム側で相対解釈
            return WaitOKSince(before, 5000);
            };
        // 片軸（必要時）
        cb.moveDX = [self](double dx, const wchar_t* label) -> bool {
            CString log; log.Format(L"MOVE_X,%.3f (%s)", dx, label ? label : L"");
            PostColoredLog(self, RGB(64, 128, 255), log);
            int before = g_okSeq.load();
            self->m_lastCmdTok = L"MOVE2";   // 応答はOKのみなのでトークンはMOVE2でまとめておく
            self->m_comm.AsyncMoveX(dx);
            return WaitOKSince(before, 5000);
            };
        cb.moveDY = [self](double dy, const wchar_t* label) -> bool {
            CString log; log.Format(L"MOVE_Y,%.3f (%s)", dy, label ? label : L"");
            PostColoredLog(self, RGB(64, 128, 255), log);
            int before = g_okSeq.load();
            self->m_lastCmdTok = L"MOVE2";
            self->m_comm.AsyncMoveY(dy);
            return WaitOKSince(before, 5000);
            };

        cb.capture = [](int col, int row, const wchar_t* tag) {
            (void)CaptureAndQueue(col, row, tag);
            };
        cb.shouldStop = []() { return g_stop.load(); };
        cb.log = [self](const wchar_t* s) { PostColoredLog(self, RGB(64, 128, 255), CString(s)); self->SetMessageText(CString(s)); };
        cb.home = [self]() -> bool {
            PostColoredLog(self, RGB(64, 128, 255), L"HOME");
            int before = g_okSeq.load();
            self->m_lastCmdTok = L"HOME";
            self->m_comm.AsyncHome();
            return WaitOKSince(before, 10000);
            };

        run1010::Execute(cb);

        // 完了通知（COMPLETE 扱い）
        self->m_lastCmdTok = L"COMPLETE";
        self->Sim_PostLine(L"OK");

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
