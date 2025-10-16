#pragma once
// CaptureThread.h  — MFC撮影スレッド（LANのみ：PD4 + eBUS）
// 依存: eBUS C++ SDK, WinSock2, MFC (CWinThread)

#include <afxwin.h>
#include <string>
#include <vector>

// ---- UI通知メッセージ（必要に応じて変えてOK）----
#ifndef WMU_CAPTURE_LOG
#define WMU_CAPTURE_LOG        (WM_APP + 101) // wParam=0, lParam=(LPARAM)CString*（newで渡す→受信側でdelete）
#define WMU_CAPTURE_PROGRESS   (WM_APP + 102) // wParam=進捗(0-100), lParam=0
#define WMU_CAPTURE_DONE       (WM_APP + 103) // wParam=0, lParam=0
#define WMU_CAPTURE_ERROR      (WM_APP + 104) // wParam=0, lParam=(LPARAM)CString*（new→受信側でdelete）
#endif

// ---- 撮影モード ----
enum class CaptureMode { PS, ALLON, BOTH };

// ---- パラメータ ----
struct CaptureConfig {
    // カメラ／PD4
    std::string camIP = "172.16.180.230";
    std::string pd4IP = "192.168.0.50";
    unsigned short pd4Port = 10000;

    // 保存
    std::string outDir = ".";

    // 動作
    CaptureMode mode = CaptureMode::BOTH;
    int repeat = 1;
    int stabilize_us = 1500; // PS: 各CH点灯→Trigger
    int allon_us = 1500; // 全灯→Trigger

    // PD4 コマンド（取説に合わせて**必ず差し替え**）
    std::vector<std::string> cmdForCh = { "@AA...CH1_ON", "@AA...CH2_ON", "@AA...CH3_ON", "@AA...CH4_ON" };
    std::string cmdAllOn = "@AA...ALL_ON";
    std::string cmdAllOff = "@AA...ALL_OFF";
    std::vector<std::string> initCmds; // 例: レシピ呼出等
    bool useChecksum = false; // 機種で要求されるならtrue
};

// ---- スレッド本体 ----
class CCaptureThread : public CWinThread
{
    DECLARE_DYNCREATE(CCaptureThread)
public:
    CCaptureThread();                    // AfxBeginThread用のデフォルトCTor
    virtual ~CCaptureThread();

    // 起動前に設定する
    void SetConfig(const CaptureConfig& cfg) { m_cfg = cfg; }
    void SetOwner(HWND hOwner) { m_hOwner = hOwner; }

    // 外部から停止要求
    void RequestStop();

    // 起動ユーティリティ
    static CCaptureThread* Start(const CaptureConfig& cfg, HWND hOwner);

protected:
    // CWinThread
    virtual BOOL InitInstance() override;
    virtual int  ExitInstance() override;
    virtual int  Run() override;

private:
    // 内部ユーティリティ
    void PostLog(const CString& s);
    void PostError(const CString& s);
    bool IsStopRequested() const;

    // 実処理
    bool DoCapture();           // メイン処理 (repeat/モードに応じて回す)
    bool DoPSCycle(const CString& tag, int* pProgressBase);      // 4方向順次
    bool DoAllOnShot(const CString& tag, int* pProgressBase);    // 全灯

private:
    // 設定・状態
    CaptureConfig m_cfg{};
    HWND m_hOwner = nullptr;
    HANDLE m_hStop = nullptr;

    // 低レベル実装（.cpp内に定義）
    class PD4Client;
    class CameraSession;

    PD4Client* m_pd4 = nullptr;
    CameraSession* m_cam = nullptr;
};
