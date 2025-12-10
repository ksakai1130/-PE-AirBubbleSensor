// MainFrm.h : CMainFrame クラスのインターフェイス
// ----------------------------------------------------------------------------
// このプログラム（PE250925 アプリ）の役割まとめ
//  - UIフレーム（メニュー/ツールバー/ドッキング/ステータスバー）
//  - シリアル通信ラッパ ArduinoCommCSV の保持（by-value）
//  - 受信行の処理とUI反映（EventRouter 経由）
//  - 音声通知（AudioNotifier）とミュート表示の管理
//  - 画像検査ランタイム（RunEngine）の開始/停止とログ表示
//  - 簡易コンソール（CmdConsole：Ctrl+L）とSIM受信注入
//  - 色付きシリアルログの受け取り（OutputWnd 経由）
// ----------------------------------------------------------------------------

#pragma once

#include <afxwin.h>
#include <afxext.h>
#include <atomic>

// ---- UIペイン類（by-value で持つので完全型が必要） ----
#include "FileView.h"
#include "ClassView.h"
#include "OutputWnd.h"
#include "PropertiesWnd.h"
#include "SerialPane.h"

// ---- 実機通信用ラッパ（by-value） ----
#include "motion/ArduinoComm_CSV.h"

// ---- 追加：分割したモジュール群 ----
#include "util/Strings.h"         // UiState / ToJP
#include "notify/AudioNotifier.h" // 音声通知
#include "ui/CmdConsole.h"        // 簡易コンソール
#include "runtime/RunEngine.h"    // 走行・検査ランタイム

// ★ 追加：フォトメト撮影エンジン
#include "CPhotometricCaptureThread.h"

class CMainFrame : public CFrameWndEx
{
protected:
    CMainFrame() noexcept;
    DECLARE_DYNCREATE(CMainFrame)

    // ==== 状態・サービス（分割後） ====
public:
    // 通信
    ArduinoCommCSV m_comm;            // シリアル制御ラッパ

    // ★ フォトメト撮影エンジン（カメラ＋PD4）
    CPhotometricCaptureThread m_photo;

    // 音声／コンソール／ランエンジン
    AudioNotifier  m_audio;           // WAVロード＆再生・ミュート
    CmdConsole     m_cmd;             // Ctrl+L 入力欄
    RunEngine      m_run;             // 画像検査ランタイム

    // 表示用の内部状態（NO-STATUS：PC内で推定・更新）
    UiState m_state = UiState::Idle;  // 0:IDLE 1:READY 2:RUN 3:COMPLETE 4:ERROR 5:ESTOP
    CString m_mode = L"STOP";         // "RUN"/"STOP"
    int     m_err = 0;
    int     m_pallet = 0;
    int     m_work = 0;
    double  m_x = 0.0;
    double  m_y = 0.0;

    // OK応答の連番＆直近送信コマンド（RunEngineとの同期に使用）
    std::atomic<int> m_okSeq{ 0 };
    CString          m_lastCmdTok;

    // 簡易コマンドライン（見た目の管理だけここで）
    BOOL   m_cmdVisible = FALSE;
    void   ShowCmdEdit(BOOL on);
    void   ExecCommandLine(const CString& line);
    void   Sim_PostLine(LPCWSTR s);     // 受信の擬似注入（デバッグ用）

    // ==== フレーム標準オーバーライド ====
public:
    virtual BOOL PreCreateWindow(CREATESTRUCT& cs);
    virtual BOOL LoadFrame(UINT nIDResource, DWORD dwDefaultStyle = WS_OVERLAPPEDWINDOW | FWS_ADDTOTITLE,
        CWnd* pParentWnd = nullptr, CCreateContext* pContext = nullptr);
    virtual BOOL PreTranslateMessage(MSG* pMsg) override;

    // ==== 実装 ====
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
    CSerialPane       m_wndSerial;     // 左ドッキングのシリアルペイン

    // ==== メッセージ割り当て ====
protected:
    afx_msg int     OnCreate(LPCREATESTRUCT lpCreateStruct);
    afx_msg void    OnViewCustomize();
    afx_msg LRESULT OnToolbarCreateNew(WPARAM wp, LPARAM lp);
    afx_msg void    OnApplicationLook(UINT id);
    afx_msg void    OnUpdateApplicationLook(CCmdUI* pCmdUI);
    afx_msg void    OnSettingChange(UINT uFlags, LPCTSTR lpszSection);

    // ホットキー・タイマ（Ctrl+L / 将来用）
    afx_msg void    OnHotKey(UINT nHotKeyId, UINT nKey1, UINT nKey2);
    afx_msg void    OnTimer(UINT_PTR nIDEvent);

    // ==== Motion CSV：ハンドラ ====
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
    afx_msg void    OnDestroy();               // 終了時にClose/Join

    // 追加：色付きログ受信（OutputWnd 経由でUIへ反映）
    afx_msg LRESULT OnAppendLog(WPARAM wParam, LPARAM lParam);

    // ★追加：キャプチャスレッドのログを受け取って出力ペインへ流す
    afx_msg LRESULT OnCaptureLog(WPARAM wParam, LPARAM lParam);

    DECLARE_MESSAGE_MAP()

    // ==== 内部ヘルパ ====
    BOOL CreateDockingWindows();
    void SetDockingWindowIcons(BOOL bHiColorIcons);
    void UpdateStatusBar();                    // UiState/Mode から1行要約表示
};
