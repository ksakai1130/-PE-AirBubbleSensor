#pragma once
#include <windows.h>

// ===== Doc/View/Comm 全体で使うアプリ内メッセージIDを統一 =====
#ifndef WM_APP_SERIAL_LINE
#define WM_APP_SERIAL_LINE       (WM_APP + 100)  // WP: len, LP: new CString*(line)
#endif
#ifndef WM_APP_REQ_DONE
#define WM_APP_REQ_DONE          (WM_APP + 101)  // WP: token, LP: new CString*("OK"/"ERR,..."/"STATUS,...")
#endif
#ifndef WM_APP_STATUS_TICK
#define WM_APP_STATUS_TICK       (WM_APP + 102)  // 省略可: 周期ステータス用
#endif
#ifndef WM_APP_UPDATE_STATUS_TIME
#define WM_APP_UPDATE_STATUS_TIME (WM_APP + 110) // Doc→View: 状態更新（LPは将来互換で CString* 可）
#endif

// ===== Doc/View 共通で使う“運転状態”の列挙 =====
enum class RunStatus {
    Standby,   // 待機
    Ready,     // 準備完了
    Running,   // 運転中
    Done,      // 検査終了
    Abnormal,  // 異常
    EStop      // 非常停止
};
