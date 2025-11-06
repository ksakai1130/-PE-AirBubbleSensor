// motion/ArduinoComm_CSV.h
#pragma once

#include <windows.h>
#include <string>
#include <cstdint>
#include <atomic>

// NO-STATUS スタブ版
// - STATUSポーリングは行わない
// - 送信後、短時間で OK を返すのみ（UI配線確認用）

class ArduinoCommCSV {
public:
    ArduinoCommCSV();
    ~ArduinoCommCSV();

    bool Open(const std::wstring& port, uint32_t baud, HWND hwndNotify);
    void Close();

    // 非同期要求（完了時に WM_APP_REQ_DONE と WM_APP_SERIAL_LINE を投げる）
    int AsyncHome();
    int AsyncMoveX(double x);
    int AsyncMoveY(double y);
    int AsyncMove2(double x, double y);
    int AsyncStop();
    int AsyncReset();
    int AsyncModeRun();
    int AsyncModeStop();
    int AsyncComplete(); // 必要なら使用可（ここではOK返し）

    // 互換の空実装（NO-STATUSのため何もしない）
    void StartStatusPolling(uint32_t /*ms*/ = 0) {}
    void StopStatusPolling() {}

    // 任意の受信行をUIへ流すヘルパ（必要時のみ）
    void OnLineFromWorker(const std::string& lineUtf8);

private:
    template<class Fn>
    int launchReq(Fn fn, const wchar_t* name);

private:
    HWND              m_hwnd = nullptr;
    std::atomic<bool> m_isOpen{ false };
    std::atomic<int>  m_seq{ 0 };
};
