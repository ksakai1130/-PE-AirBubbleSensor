/*
 * PE250925.cpp
 * ----------------------------------------------------------------------------
 * 目的:
 *   - MFCアプリ本体（theApp を含む）。UI 初期化・SDI ドキュメント/ビュー/フレームの
 *     構築を行い、起動/終了で PC(マスター)制御スレッドを Start/Stop する。
 *
 * 注意:
 *   - 制御ロジックは pe_master.{h,cpp} 側に分離済み。本ファイルは MFC 周りのみ。
 *   - UserImages.bmp が無いという MFC の警告ログは UI カスタム画像が無いだけで無害。
 * ----------------------------------------------------------------------------
 */

#include "pch.h"
#include "framework.h"
#include "afxwinappex.h"
#include "afxdialogex.h"

#include "PE250925.h"
#include "MainFrm.h"
#include <afxrich.h>
#include "PE250925Doc.h"
#include "PE250925View.h"

 // マスター制御 API
#include "pe_master.h"

#ifdef _DEBUG
#  define new DEBUG_NEW
#endif

// ============================================================================
// CPE250925App
// ============================================================================

BEGIN_MESSAGE_MAP(CPE250925App, CWinAppEx)
    ON_COMMAND(ID_APP_ABOUT, &CPE250925App::OnAppAbout)
    // 標準のファイル基本ドキュメント コマンド
    ON_COMMAND(ID_FILE_NEW, &CWinAppEx::OnFileNew)
    ON_COMMAND(ID_FILE_OPEN, &CWinAppEx::OnFileOpen)
    // 標準の印刷セットアップ コマンド
    ON_COMMAND(ID_FILE_PRINT_SETUP, &CWinAppEx::OnFilePrintSetup)
END_MESSAGE_MAP()

// アプリケーションの構築
CPE250925App::CPE250925App() noexcept
{
    m_bHiColorIcons = TRUE;
    m_nAppLook = 0;
    m_dwRestartManagerSupportFlags = AFX_RESTART_MANAGER_SUPPORT_ALL_ASPECTS;

#ifdef _MANAGED
    // マネージド例外の既定モード
    System::Windows::Forms::Application::SetUnhandledExceptionMode(
        System::Windows::Forms::UnhandledExceptionMode::ThrowException);
#endif

    // アプリケーション ID を一意に
    SetAppID(_T("PE250925.AppID.NoVersion"));
}

// 唯一の CPE250925App オブジェクト（theApp はここ）
CPE250925App theApp;

// アプリケーションの初期化
BOOL CPE250925App::InitInstance()
{
    // 共通コントロール初期化
    INITCOMMONCONTROLSEX InitCtrls{};
    InitCtrls.dwSize = sizeof(InitCtrls);
    InitCtrls.dwICC = ICC_WIN95_CLASSES;
    InitCommonControlsEx(&InitCtrls);

    CWinAppEx::InitInstance();

    // OLE 初期化
    if (!AfxOleInit())
    {
        AfxMessageBox(IDP_OLE_INIT_FAILED);
        return FALSE;
    }
    AfxEnableControlContainer();
    EnableTaskbarInteraction(FALSE);

#ifndef _AFX_NO_RICHEDIT_SUPPORT
    // RichEdit 5 が使えない環境では 2 を使用
    if (!AfxInitRichEdit5()) AfxInitRichEdit2();
#endif

    // レジストリ/MRU など
    SetRegistryKey(_T("アプリケーション ウィザードで生成されたローカル アプリケーション"));
    LoadStdProfileSettings(4);

    // マネージャ各種
    InitContextMenuManager();
    InitKeyboardManager();
    InitTooltipManager();
    {
        CMFCToolTipInfo ttParams;
        ttParams.m_bVislManagerTheme = TRUE;
        GetTooltipManager()->SetTooltipParams(
            AFX_TOOLTIP_TYPE_ALL, RUNTIME_CLASS(CMFCToolTipCtrl), &ttParams);
    }

    // ドキュメント テンプレート (SDI)
    CSingleDocTemplate* pDocTemplate = new CSingleDocTemplate(
        IDR_MAINFRAME,
        RUNTIME_CLASS(CPE250925Doc),
        RUNTIME_CLASS(CMainFrame),
        RUNTIME_CLASS(CPE250925View));
    if (!pDocTemplate)
        return FALSE;
    AddDocTemplate(pDocTemplate);

    // コマンドライン解析 & シェルコマンドのディスパッチ
    CCommandLineInfo cmdInfo;
    ParseCommandLine(cmdInfo);
    if (!ProcessShellCommand(cmdInfo))
        return FALSE;

    // メインウィンドウ表示
    m_pMainWnd->ShowWindow(SW_SHOW);
    m_pMainWnd->UpdateWindow();

    // ====== ここで PC(マスター)制御スレッドを起動 ======
    // 既定 COM ポートで開始（必要なら pe_master::Start(L"COMx") に変更）
    if (!pe_master::IsRunning())
        pe_master::Start(L"COM3");

    return TRUE;
}

// 終了処理
int CPE250925App::ExitInstance()
{
    // ====== PC(マスター)制御スレッドを停止 ======
    pe_master::Stop();

    AfxOleTerm(FALSE);
    return CWinAppEx::ExitInstance();
}

// ============================================================================
// バージョン情報ダイアログ
// ============================================================================

class CAboutDlg : public CDialogEx
{
public:
    CAboutDlg() noexcept : CDialogEx(IDD_ABOUTBOX) {}

protected:
    void DoDataExchange(CDataExchange* pDX) override
    {
        CDialogEx::DoDataExchange(pDX);
    }

    DECLARE_MESSAGE_MAP()
};

BEGIN_MESSAGE_MAP(CAboutDlg, CDialogEx)
END_MESSAGE_MAP()

void CPE250925App::OnAppAbout()
{
    CAboutDlg aboutDlg;
    aboutDlg.DoModal();
}

// ============================================================================
// 追加の状態保存/読込（必要なら拡張）
// ============================================================================

void CPE250925App::PreLoadState()
{
    BOOL bNameValid;
    CString strName;

    bNameValid = strName.LoadString(IDS_EDIT_MENU);
    ASSERT(bNameValid);
    GetContextMenuManager()->AddMenu(strName, IDR_POPUP_EDIT);

    bNameValid = strName.LoadString(IDS_EXPLORER);
    ASSERT(bNameValid);
    GetContextMenuManager()->AddMenu(strName, IDR_POPUP_EXPLORER);
}

void CPE250925App::LoadCustomState() {}
void CPE250925App::SaveCustomState() {}
