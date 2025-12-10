// StatusDefs.h
#pragma once
#include <afxwin.h>     // WM_APP 用（既にどこかでincludeしてたら省略可）

// ラン状態（Doc / View / pe_master で共通使用）
enum class RunStatus : int
{
    Standby = 0,   // 待機
    Ready,         // 準備完了
    Running,       // 運転中
    Complete,      // 検査終了
    Abnormal,      // 異常
    EStop          // 非常停止
};

// Doc → View 状態通知（lParam に時刻文字列ポインタ or 0）
constexpr UINT WM_APP_UPDATE_STATUS_TIME = WM_APP + 1;
