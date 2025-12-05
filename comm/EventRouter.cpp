// EventRouter.cpp

#include "pch.h"
#include "EventRouter.h"
#include <string>   // ★ std::wstring 用

void EventRouter::onSerialLine(const CString& lineIn, int& okSeq)
{
    CString line = lineIn;
    CString lcline = line;
    line.Trim();
    lcline.MakeLower();

    auto eq = [&](LPCWSTR s) { return lcline == CString(s).MakeLower(); };

    // 優先度: ESTOP > ERR > OK > STATUS > その他EVENT
    if (eq(L"event,estop")) {
        if (m.audio) m.audio->play(AudioEvent::Estop);
        if (m.setMode)  m.setMode(L"STOP");
        if (m.setState) m.setState(UiState::Estop);
        if (m.setMessage) m.setMessage(std::wstring(line.GetString()));
        if (m.updateStatusBar) m.updateStatusBar();
        if (m.stopRun) m.stopRun();
        return;
    }
    if (lcline.Left(4) == L"err,") {
        if (m.audio) m.audio->play(AudioEvent::Error);
        if (m.setMode)  m.setMode(L"STOP");
        if (m.setState) m.setState(UiState::Error);
        if (m.setMessage) m.setMessage(std::wstring(line.GetString()));
        if (m.updateStatusBar) m.updateStatusBar();
        if (m.stopRun) m.stopRun();
        return;
    }
    if (eq(L"ok")) {
        // 直前トークンで分岐は MainFrame 側と同じロジックを踏襲
        ++okSeq;
        if (m.updateStatusBar) m.updateStatusBar();
        if (m.setMessage) m.setMessage(std::wstring(L"OK"));
        return;
    }

    // STATUS/UI,STATUS
    if (eq(L"status,ready") || eq(L"ui,status,ready")) {
        if (m.setState) m.setState(UiState::Ready);
        if (m.setMode)  m.setMode(L"STOP");
        if (m.updateStatusBar) m.updateStatusBar();
        if (m.setMessage) m.setMessage(eq(L"status,ready")
            ? std::wstring(L"STATUS,READY")
            : std::wstring(L"UI,STATUS,READY"));
        return;
    }
    if (eq(L"status,run") || eq(L"ui,status,run")) {
        if (m.setState) m.setState(UiState::Run);
        if (m.setMode)  m.setMode(L"RUN");
        if (m.updateStatusBar) m.updateStatusBar();
        if (m.setMessage) m.setMessage(eq(L"status,run")
            ? std::wstring(L"STATUS,RUN")
            : std::wstring(L"UI,STATUS,RUN"));
        return;
    }
    if (eq(L"status,complete") || eq(L"ui,status,complete")) {
        if (m.setState) m.setState(UiState::Complete);
        if (m.setMode)  m.setMode(L"STOP");
        if (m.updateStatusBar) m.updateStatusBar();
        if (m.setMessage) m.setMessage(eq(L"status,complete")
            ? std::wstring(L"STATUS,COMPLETE")
            : std::wstring(L"UI,STATUS,COMPLETE"));
        return;
    }
    if (eq(L"status,estop") || eq(L"ui,status,estop")) {
        if (m.setState) m.setState(UiState::Estop);
        if (m.setMode)  m.setMode(L"STOP");
        if (m.updateStatusBar) m.updateStatusBar();
        if (m.setMessage) m.setMessage(eq(L"status,estop")
            ? std::wstring(L"STATUS,ESTOP")
            : std::wstring(L"UI,STATUS,ESTOP"));
        if (m.stopRun) m.stopRun();
        return;
    }

    // ボタン（通知のみ）
    if (eq(L"event,home")) {
        if (m.sendHOME) m.sendHOME();
        if (m.setMessage) m.setMessage(std::wstring(L"HOMEボタン検出 → HOME送信"));
        return;
    }
    if (eq(L"event,start")) {
        if (m.sendMODE_RUN) m.sendMODE_RUN();
        if (m.setMessage) m.setMessage(std::wstring(L"STARTボタン検出 → MODE,RUN送信"));
        return;
    }

    // その他はそのまま表示
    if (m.setMessage) m.setMessage(std::wstring(line.GetString()));
}
