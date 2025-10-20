// ArduinoComm_CSV.cpp
#include "pch.h"
#include "ArduinoComm_CSV.h"
#include "../MotionMessages.h"     // WM_APP_* 定義
#include "../SerialLogHelper.h"    // 色付きログ
#include <atlconv.h>
#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

// ★ コア実装を同一TUに取り込む（※別プロジェクト/別TUでは「ビルドから除外」必須）
#include "../pc_serial_csv_v1_1.cpp" // ← ここでのみ取り込む

ArduinoCommCSV::ArduinoCommCSV() {}
ArduinoCommCSV::~ArduinoCommCSV() { Close(); }

bool ArduinoCommCSV::Open(const std::wstring& port, uint32_t baud, HWND hNotify) {
    hNotify_ = hNotify;
    core_ = new SerialLineClient();
    core_->setOnLine([this](const std::string& s) { OnLineFromWorker(s); });
    if (!core_->open(port, baud)) { delete core_; core_ = nullptr; return false; }
    cli_ = new ArduinoCsvClient{ *core_ };
    return true;
}

void ArduinoCommCSV::Close() {
    StopStatusPolling();
    if (core_) { core_->close(); delete core_; core_ = nullptr; }
    if (cli_) { delete cli_;    cli_ = nullptr; }
}

template<class Fn>
int ArduinoCommCSV::launchReq(Fn fn, const wchar_t* tag) {
    static std::atomic<int> s_token{ 1 };
    const int token = s_token++;
    std::thread([this, token, fn, tag] {
        bool ok = false;
        try { ok = fn(); }
        catch (...) { ok = false; }
        ::CString* p = new ::CString(ok ? L"OK" : (::CString(L"ERR,") + tag));
        if (hNotify_) ::PostMessage(hNotify_, WM_APP_REQ_DONE, (WPARAM)token, (LPARAM)p);
        }).detach();
    return token;
}

int ArduinoCommCSV::AsyncHome() { return launchReq([&] { return cli_->home();    }, L"HOME"); }
int ArduinoCommCSV::AsyncMoveX(double x) { return launchReq([&] { return cli_->moveX(x); }, L"MOVE_X"); }
int ArduinoCommCSV::AsyncMoveY(double y) { return launchReq([&] { return cli_->moveY(y); }, L"MOVE_Y"); }
int ArduinoCommCSV::AsyncMove2(double x, double y) { return launchReq([&] { return cli_->move2(x, y); }, L"MOVE2"); }
int ArduinoCommCSV::AsyncStop() { return launchReq([&] { return cli_->stop();    }, L"STOP"); }
int ArduinoCommCSV::AsyncReset() { return launchReq([&] { return cli_->reset();   }, L"RESET"); }
int ArduinoCommCSV::AsyncModeRun() { return launchReq([&] { return cli_->modeRun(); }, L"MODE_RUN"); }
int ArduinoCommCSV::AsyncModeStop() { return launchReq([&] { return cli_->modeStop();}, L"MODE_STOP"); }

int ArduinoCommCSV::AsyncComplete() {
    return launchReq([&] {
        auto r = core_->requestOkErr("COMPLETE\n", std::chrono::milliseconds(1000), 1);
        return r.ok;
        }, L"COMPLETE");
}

int ArduinoCommCSV::AsyncGetStatus() {
    static std::atomic<int> s_token{ 10000 };
    const int token = s_token++;
    std::thread([this, token] {
        std::string line;
        try {
            auto r = cli_->getStatus(std::chrono::milliseconds(500));
            line = r.line;
        }
        catch (...) {}
        ::CString* p = new ::CString(CA2W(line.c_str()));
        if (hNotify_) ::PostMessage(hNotify_, WM_APP_REQ_DONE, (WPARAM)token, (LPARAM)p);
        }).detach();
    return token;
}

// ★ここだけ残す（重複定義しない）
void ArduinoCommCSV::OnLineFromWorker(const std::string& s)
{
    // 受信直後にログ（青）
    LogSerial(_T("RX"), CA2W(s.c_str()), RGB(60, 120, 220));

    if (!hNotify_) return;
    ::CString* p = new ::CString(CA2W(s.c_str()));
    ::PostMessage(hNotify_, WM_APP_SERIAL_LINE, (WPARAM)s.size(), (LPARAM)p);
}

void ArduinoCommCSV::StartStatusPolling(int intervalMs) {
    if (pollRun_) return;
    pollRun_ = true;
    pollThread_ = std::thread([this, intervalMs] {
        while (pollRun_) {
            try {
                auto r = cli_->getStatus(std::chrono::milliseconds(500));
                ::CString* p = new ::CString(CA2W(r.line.c_str()));
                if (hNotify_) ::PostMessage(hNotify_, WM_APP_REQ_DONE, (WPARAM)0, (LPARAM)p);
            }
            catch (...) {}
            std::this_thread::sleep_for(std::chrono::milliseconds(intervalMs));
        }
        });
}

void ArduinoCommCSV::StopStatusPolling() {
    if (!pollRun_) return;
    pollRun_ = false;
    if (pollThread_.joinable()) pollThread_.join();
}
