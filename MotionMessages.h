#pragma once
// MotionMessages.h
// アプリ内で使う WM_APP 系メッセージと共通ステータスの単一ソース

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

// ====== アプリ内メッセージ（重複定義を避けるため ここを唯一の定義に） ======
// 受信1行（Arduino/シミュレータ → UI）: lParam = new CString*（UI側で delete）/ wParam = 受信長
#ifndef WM_APP_SERIAL_LINE
#define WM_APP_SERIAL_LINE         (WM_APP + 101)
#endif

// 非同期要求完了（AsyncXXX → UI）: lParam = new CString*("OK" または "ERR,XXX") / wParam = token
#ifndef WM_APP_REQ_DONE
#define WM_APP_REQ_DONE            (WM_APP + 102)
#endif

// Doc → View: ラン状態更新通知（WPARAM: RunStatus, LPARAM: 0）
#ifndef WM_APP_UPDATE_STATUS_TIME
#define WM_APP_UPDATE_STATUS_TIME  (WM_APP + 103)
#endif

// 色付きログ（どこからでも）: lParam = new CString*("[TAG] ...") / wParam = COLORREF
#ifndef WM_APP_APPEND_LOG
#define WM_APP_APPEND_LOG          (WM_APP + 210)
#endif

// ====== 共通ランステータス ======
// NOTE: 値は UI 表示ロジックとCSVなど外部出力に使うため固定。
// MainFrm 側の 0:IDLE 1:READY 2:RUN 3:COMPLETE 4:ERROR 5:ESTOP に合わせている。
enum class RunStatus : int {
    Standby = 0,  // IDLE
    Ready = 1,  // READY
    Running = 2,  // RUN
    Complete = 3,  // COMPLETE
    Done = 3,  // 互換エイリアス
    Abnormal = 4,  // ERROR
    EStop = 5,  // ESTOP
};
