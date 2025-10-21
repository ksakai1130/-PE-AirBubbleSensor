// MainFrm.h : CMainFrame クラスのインターフェイス
//
#pragma once

#include <afxwin.h>
#include <afxext.h>

// これらはメンバを by-value で持つため完全型が必要（＝ここで include）
#include "FileView.h"
#include "ClassView.h"
#include "OutputWnd.h"
#include "PropertiesWnd.h"
#include "SerialPane.h"

// 実機通信用ラッパ（こちらも by-value で持つ）
#include "motion_csv/ArduinoComm_CSV.h"  // CSV通信ラッパ

class CMainFrame : public CFrameWndEx
{
protected: // シリアル化からのみ作成します。
    CMainFrame() noexcept;
    DECLARE_DYNCREATE(CMainFrame)

public: // ★ Motion CSV 追加（状態・音声関連）
    ArduinoCommCSV m_comm;        // シリアル制御ラッパ
    bool   m_mute = false;        // 夜間モード（音声ミュート）

    // 再生するWAV（EXE直下の VOICEVOX フォルダから）
    CString m_wavRun;
    CString m_wavEstop;
    CString m_wavErr;
    CString m_wavComplete;

    // STATUSの保持
    int     m_state = 0;
    int     m_err = 0;
    int     m_pallet = 0;
    int     m_work = 0;
    double  m_x = 0.0;
    double  m_y = 0.0;
    CString m_mode;               // "RUN"/"STOP" など

    // --- 簡易コマンドライン（Ctrl+L で表示/非表示） ---
    CEdit  m_cmdEdit;
    BOOL   m_cmdVisible = FALSE;
    void   ShowCmdEdit(BOOL on);
    void   ExecCommandLine(const CString& line);
    void   Sim_PostLine(LPCWSTR s);        // 受信の擬似注入
    void   Sim_ToggleStatusTimer();        // 擬似STATUSのトグル

    // オーバーライド
public:
    virtual BOOL PreCreateWindow(CREATESTRUCT& cs);
    virtual BOOL LoadFrame(UINT nIDResource, DWORD dwDefaultStyle = WS_OVERLAPPEDWINDOW | FWS_ADDTOTITLE,
        CWnd* pParentWnd = nullptr, CCreateContext* pContext = nullptr);
    virtual BOOL PreTranslateMessage(MSG* pMsg) override;

    // 実装
public:
    virtual ~CMainFrame();
#ifdef _DEBUG
    virtual void AssertValid() const;
    virtual void Dump(CDumpContext& dc) const;
#endif

protected:  // コントロール バー用メンバー
    CMFCMenuBar       m_wndMenuBar;
    CMFCToolBar       m_wndToolBar;
    CMFCStatusBar     m_wndStatusBar;
    CMFCToolBarImages m_UserImages;
    CFileView         m_wndFileView;
    CClassView        m_wndClassView;
    COutputWnd        m_wndOutput;
    CPropertiesWnd    m_wndProperties;

    // ★ Serialペイン（左側にドッキング）
    CSerialPane       m_wndSerial;

protected: // メッセージ割り当て関数
    afx_msg int     OnCreate(LPCREATESTRUCT lpCreateStruct);
    afx_msg void    OnViewCustomize();
    afx_msg LRESULT OnToolbarCreateNew(WPARAM wp, LPARAM lp);
    afx_msg void    OnApplicationLook(UINT id);
    afx_msg void    OnUpdateApplicationLook(CCmdUI* pCmdUI);
    afx_msg void    OnSettingChange(UINT uFlags, LPCTSTR lpszSection);

    // ホットキー・タイマ（Ctrl+L / 擬似STATUS）
    afx_msg void    OnHotKey(UINT nHotKeyId, UINT nKey1, UINT nKey2);
    afx_msg void    OnTimer(UINT_PTR nIDEvent);

    // ★ Motion CSV 追加（ハンドラ）
    afx_msg LRESULT OnSerialLine(WPARAM, LPARAM);
    afx_msg LRESULT OnReqDone(WPARAM, LPARAM);
    afx_msg void    OnSerialConnect();
    afx_msg void    OnSerialDisconnect();
    afx_msg void    OnCmdHome();
    afx_msg void    OnCmdMove2();
    afx_msg void    OnCmdStop();
    afx_msg void    OnCmdReset();
    afx_msg void    OnModeRun();
    afx_msg void    OnModeStop();
    afx_msg void    OnToggleMute();
    afx_msg void    OnDestroy();   // 終了時にClose

    // ★ 追加：色付きログ受信（OutputWnd 経由）
    afx_msg LRESULT OnAppendLog(WPARAM wParam, LPARAM lParam);

    DECLARE_MESSAGE_MAP()

    // 内部ヘルパ
    BOOL CreateDockingWindows();
    void SetDockingWindowIcons(BOOL bHiColorIcons);
    void PlayWavIf(const CString& path);
    void UpdateStatusBar();
    bool ParseStatusLine(const CString& line);
};
