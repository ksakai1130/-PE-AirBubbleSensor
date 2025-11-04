// StatusDefs.h
#pragma once

// 画面・Doc・受信の共通RunStatus
enum class RunStatus
{
    Standby,   // 待機
    Ready,     // 準備完了
    Running,   // 運転中
    Done,      // 検査終了
    Abnormal,  // 異常
    EStop      // 非常停止
};
