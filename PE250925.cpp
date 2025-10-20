// PE250925.cpp : アプリケーションのクラス動作を定義します。
//

#include "pch.h"
#include "framework.h"
#include "afxwinappex.h"
#include "afxdialogex.h"
#include "PE250925.h"
#include "MainFrm.h"
#include <afxrich.h> 

#include "PE250925Doc.h"
#include "PE250925View.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

// CPE250925App
BEGIN_MESSAGE_MAP(CPE250925App, CWinAppEx)
    ON_COMMAND(ID_APP_ABOUT, &CPE250925App::OnAppAbout)
    // 標準のファイル基本ドキュメント コマンド
    ON_COMMAND(ID_FILE_NEW, &CWinAppEx::OnFileNew)
    ON_COMMAND(ID_FILE_OPEN, &CWinAppEx::OnFileOpen)
    // 標準の印刷セットアップ コマンド
    ON_COMMAND(ID_FILE_PRINT_SETUP, &CWinAppEx::OnFilePrintSetup)
END_MESSAGE_MAP()

// CPE250925App の構築
CPE250925App::CPE250925App() noexcept
{
    m_bHiColorIcons = TRUE;
    m_nAppLook = 0;
    m_dwRestartManagerSupportFlags = AFX_RESTART_MANAGER_SUPPORT_ALL_ASPECTS;
#ifdef _MANAGED
    System::Windows::Forms::Application::SetUnhandledExceptionMode(System::Windows::Forms::UnhandledExceptionMode::ThrowException);
#endif
    SetAppID(_T("PE250925.AppID.NoVersion"));
}

// 唯一の CPE250925App オブジェクト
CPE250925App theApp;

// CPE250925App の初期化
BOOL CPE250925App::InitInstance()
{
    INITCOMMONCONTROLSEX InitCtrls{};
    InitCtrls.dwSize = sizeof(InitCtrls);
    InitCtrls.dwICC = ICC_WIN95_CLASSES;
    InitCommonControlsEx(&InitCtrls);

    CWinAppEx::InitInstance();

    // OLE 初期化
    if (!AfxOleInit()) {
        AfxMessageBox(IDP_OLE_INIT_FAILED);
        return FALSE;
    }
    AfxEnableControlContainer();
    EnableTaskbarInteraction(FALSE);

    
#ifndef _AFX_NO_RICHEDIT_SUPPORT
// 5系が使えるならそちらを優先。失敗したら2系。
    if (!AfxInitRichEdit5())
        AfxInitRichEdit2();
#endif

    // 標準初期化
    SetRegistryKey(_T("アプリケーション ウィザードで生成されたローカル アプリケーション"));
    LoadStdProfileSettings(4);

    InitContextMenuManager();
    InitKeyboardManager();
    InitTooltipManager();
    CMFCToolTipInfo ttParams;
    ttParams.m_bVislManagerTheme = TRUE;
    theApp.GetTooltipManager()->SetTooltipParams(
        AFX_TOOLTIP_TYPE_ALL, RUNTIME_CLASS(CMFCToolTipCtrl), &ttParams);

    // ドキュメント テンプレート
    CSingleDocTemplate* pDocTemplate = new CSingleDocTemplate(
        IDR_MAINFRAME,
        RUNTIME_CLASS(CPE250925Doc),
        RUNTIME_CLASS(CMainFrame),
        RUNTIME_CLASS(CPE250925View));
    if (!pDocTemplate) return FALSE;
    AddDocTemplate(pDocTemplate);

    // コマンドライン解析
    CCommandLineInfo cmdInfo;
    ParseCommandLine(cmdInfo);

    // シェルコマンドのディスパッチ
    if (!ProcessShellCommand(cmdInfo)) return FALSE;

    // メインウィンドウ表示
    m_pMainWnd->ShowWindow(SW_SHOW);
    m_pMainWnd->UpdateWindow();
    return TRUE;
}

int CPE250925App::ExitInstance()
{
    AfxOleTerm(FALSE);
    return CWinAppEx::ExitInstance();
}

// バージョンダイアログ
class CAboutDlg : public CDialogEx
{
public:
    CAboutDlg() noexcept;
#ifdef AFX_DESIGN_TIME
    enum { IDD = IDD_ABOUTBOX };
#endif
protected:
    virtual void DoDataExchange(CDataExchange* pDX);
    DECLARE_MESSAGE_MAP()
};

CAboutDlg::CAboutDlg() noexcept : CDialogEx(IDD_ABOUTBOX) {}
void CAboutDlg::DoDataExchange(CDataExchange* pDX) { CDialogEx::DoDataExchange(pDX); }
BEGIN_MESSAGE_MAP(CAboutDlg, CDialogEx)
END_MESSAGE_MAP()

void CPE250925App::OnAppAbout()
{
    CAboutDlg aboutDlg;
    aboutDlg.DoModal();
}

void CPE250925App::PreLoadState()
{
    BOOL bNameValid;
    CString strName;
    bNameValid = strName.LoadString(IDS_EDIT_MENU); ASSERT(bNameValid);
    GetContextMenuManager()->AddMenu(strName, IDR_POPUP_EDIT);
    bNameValid = strName.LoadString(IDS_EXPLORER); ASSERT(bNameValid);
    GetContextMenuManager()->AddMenu(strName, IDR_POPUP_EXPLORER);
}
void CPE250925App::LoadCustomState() {}
void CPE250925App::SaveCustomState() {}
