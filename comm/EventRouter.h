//EventRouter.h

#pragma once
#include <functional>
#include <string>
#include "util/Strings.h"
#include "notify/AudioNotifier.h"

// MainFrm側で渡すコールバック郡（UI更新・モード/状態・コマンド送信）
struct RouterCtx {
    // 表示
    std::function<void(const std::wstring&)> setMessage;
    std::function<void()> updateStatusBar;

    // 状態管理
    std::function<void(UiState)> setState;     // STATE
    std::function<void(const CString&)> setMode;// MODE文字列（L"RUN"/L"STOP"）

    // サウンド
    AudioNotifier* audio{ nullptr };

    // 走行制御
    std::function<void()> startRun;   // StartInspectionRun
    std::function<void()> stopRun;    // StopInspectionRun

    // コマンド送信（UI経由の実関数）
    std::function<void()> sendHOME;
    std::function<void()> sendMODE_RUN;
    std::function<void()> sendMODE_STOP;

    // OKのための直前トークンアクセス
    std::function<void(const CString&)> setLastToken;

    // UIへのSTATUS擬似注入
    std::function<void(const wchar_t*)> simPost;
};

class EventRouter {
public:
    EventRouter(RouterCtx ctx) : m(ctx) {}

    // 1行受信の処理本体
    void onSerialLine(const CString& line, int& okSeq /*ref*/);

private:
    RouterCtx m;
};
