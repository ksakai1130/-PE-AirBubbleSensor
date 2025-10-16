//ArduinoComm_CSV.h
#pragma once
#include <windows.h>
#include <thread>
#include <string>
#include <cstdint>

#include "../MotionMessages.h"   // ★ここに統一

// 前方宣言（実体は pc_serial_csv_v1_1.cpp 内）
class SerialLineClient;
struct ArduinoCsvClient;

class ArduinoCommCSV {
public:
    ArduinoCommCSV();
    ~ArduinoCommCSV();

    bool Open(const std::wstring& port, uint32_t baud, HWND hNotify);
    void Close();

    // 非同期要求（完了時 WM_APP_REQ_DONE を投げる）
    int AsyncHome();
    int AsyncMoveX(double x);
    int AsyncMoveY(double y);
    int AsyncMove2(double x, double y);
    int AsyncStop();
    int AsyncReset();
    int AsyncModeRun();
    int AsyncModeStop();
    int AsyncGetStatus(); // 単発 STATUS
    int AsyncComplete();  // COMPLETE 通知(OK/ERR待ち)

    // ステータスの周期ポーリング
    void StartStatusPolling(int intervalMs = 250);
    void StopStatusPolling();

    SerialLineClient* Core() { return core_; }

private:
    void OnLineFromWorker(const std::string& s);

    template<class Fn>
    int launchReq(Fn fn, const wchar_t* tag);

private:
    SerialLineClient* core_ = nullptr; // 所有
    ArduinoCsvClient* cli_ = nullptr; // 所有
    HWND  hNotify_ = nullptr;
    std::thread pollThread_;
    bool  pollRun_ = false;
};
