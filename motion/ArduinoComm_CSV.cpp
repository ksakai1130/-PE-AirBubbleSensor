// motion/ArduinoComm_CSV.cpp — NO-STATUS スタブ実装
#include "pch.h"
#include <windows.h>
#include <thread>
#include <atomic>
#include <string>
#include <chrono>

#include "ArduinoComm_CSV.h"
#include "../MotionMessages.h"   // WM_APP_SERIAL_LINE / WM_APP_REQ_DONE
#include "../SerialLogHelper.h"  // LogSerial
#include <atlconv.h>             // CA2W

// 完了通知と擬似受信「OK」をUIに投げる
static void PostOk(HWND h)
{
    if (!h) return;
    auto* p1 = new CString(L"OK");
    ::PostMessage(h, WM_APP_REQ_DONE, 0, (LPARAM)p1);

    auto* p2 = new CString(L"OK");
    ::PostMessage(h, WM_APP_SERIAL_LINE, 0, (LPARAM)p2);
}

ArduinoCommCSV::ArduinoCommCSV() {}
ArduinoCommCSV::~ArduinoCommCSV() { Close(); }

bool ArduinoCommCSV::Open(const std::wstring& /*port*/, uint32_t /*baud*/, HWND hwndNotify)
{
    m_hwnd = hwndNotify;
    m_isOpen = true;
    LogSerial(L"SER", L"OPEN (stub)", RGB(0, 150, 0));
    return true;
}

void ArduinoCommCSV::Close()
{
    if (!m_isOpen) return;
    m_isOpen = false;
    LogSerial(L"SER", L"CLOSE (stub)", RGB(0, 150, 0));
    m_hwnd = nullptr;
}

// 送信→10ms後にOK返し（UI配線確認用）
template<class Fn>
int ArduinoCommCSV::launchReq(Fn /*fn*/, const wchar_t* name)
{
    if (!m_isOpen) return -1;
    const int token = ++m_seq;

    if (name) {
        CString s; s.Format(L"TX %s", name);
        LogSerial(L"TX", s, RGB(0, 150, 0));
    }

    HWND h = m_hwnd;
    std::thread([h] {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        PostOk(h);
        }).detach();

    return token;
}

int ArduinoCommCSV::AsyncHome() { return launchReq([] {}, L"HOME"); }
int ArduinoCommCSV::AsyncMoveX(double /*x*/) { return launchReq([] {}, L"MOVE_X"); }
int ArduinoCommCSV::AsyncMoveY(double /*y*/) { return launchReq([] {}, L"MOVE_Y"); }
int ArduinoCommCSV::AsyncMove2(double /*x*/, double /*y*/) { return launchReq([] {}, L"MOVE2"); }
int ArduinoCommCSV::AsyncStop() { return launchReq([] {}, L"STOP"); }
int ArduinoCommCSV::AsyncReset() { return launchReq([] {}, L"RESET"); }
int ArduinoCommCSV::AsyncModeRun() { return launchReq([] {}, L"MODE,RUN"); }
int ArduinoCommCSV::AsyncModeStop() { return launchReq([] {}, L"MODE,STOP"); }
int ArduinoCommCSV::AsyncComplete() { return launchReq([] {}, L"COMPLETE"); }

void ArduinoCommCSV::OnLineFromWorker(const std::string& lineUtf8)
{
    CStringW w(CA2W(lineUtf8.c_str()));
    LogSerial(L"RX", w, RGB(60, 120, 220));
    if (!m_hwnd) return;
    auto* p = new CString(w);
    ::PostMessage(m_hwnd, WM_APP_SERIAL_LINE, (WPARAM)w.GetLength(), (LPARAM)p);
}


// motion/ArduinoComm_CSV.cpp  — 実機用（NO-STATUSプロトコル）
#include "pch.h"
#include "ArduinoComm_CSV.h"
#include "../MotionMessages.h"     // WM_APP_* 定義
#include "../SerialLogHelper.h"    // LogSerial（色付きログ）
#include <atlconv.h>
#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

//// ★ コア実装を同一TUに取り込む
////    注意: pc_serial_csv_v1_1.cpp は「プロジェクトに追加しない or ビルドから除外」して、
////          ここからのみ include してください（重複コンパイル防止のため）。
//#include "../pc_serial_csv_v1_1.cpp"
//
////------------------------------------------------------------------------------
//// ArduinoCommCSV
////------------------------------------------------------------------------------
//
//ArduinoCommCSV::ArduinoCommCSV() {}
//ArduinoCommCSV::~ArduinoCommCSV() { Close(); }
//
//bool ArduinoCommCSV::Open(const std::wstring& port, uint32_t baud, HWND hNotify)
//{
//    hNotify_ = hNotify;
//
//    // 受信1行ハンドラを繋いでコアを起動
//    core_ = new SerialLineClient();
//    core_->setOnLine([this](const std::string& s) {
//        OnLineFromWorker(s);  // そのままUIへ中継
//        });
//
//    if (!core_->open(port, baud)) {
//        delete core_; core_ = nullptr;
//        LogSerial(L"SER", L"[ERR] open failed", RGB(200, 60, 60));
//        return false;
//    }
//
//    // CSVコマンドラッパ
//    cli_ = new ArduinoCsvClient{ *core_ };
//
//    LogSerial(L"SER", (CString(L"OPEN ") + port.c_str()), RGB(0, 150, 0));
//    return true;
//}
//
//void ArduinoCommCSV::Close()
//{
//    if (core_) {
//        core_->close();
//        delete core_;
//        core_ = nullptr;
//    }
//    if (cli_) {
//        delete cli_;
//        cli_ = nullptr;
//    }
//    if (hNotify_) {
//        LogSerial(L"SER", L"CLOSE", RGB(0, 150, 0));
//    }
//    hNotify_ = nullptr;
//}
//
//// 非同期要求ランチャ
//template<class Fn>
//int ArduinoCommCSV::launchReq(Fn fn, const wchar_t* tag)
//{
//    static std::atomic<int> s_token{ 1 };
//    const int token = s_token++;
//
//    std::thread([this, token, fn, tag] {
//        bool ok = false;
//        try {
//            ok = fn();  // cli_ のAPIを叩く（内部で送信＋OK/ERR待ち等）
//        }
//        catch (...) {
//            ok = false;
//        }
//
//        // 完了通知（OK か ERR,<tag>）
//        CString* p = new CString(ok ? L"OK" : (CString(L"ERR,") + tag));
//        if (hNotify_) ::PostMessage(hNotify_, WM_APP_REQ_DONE, (WPARAM)token, (LPARAM)p);
//        }).detach();
//
//    return token;
//}
//
//// 以降、ArduinoCsvClient への委譲（NO-STATUS 運用）
//int ArduinoCommCSV::AsyncHome() { return launchReq([&] { return cli_ && cli_->home();     }, L"HOME"); }
//int ArduinoCommCSV::AsyncMoveX(double x) { return launchReq([&] { return cli_ && cli_->moveX(x);   }, L"MOVE_X"); }
//int ArduinoCommCSV::AsyncMoveY(double y) { return launchReq([&] { return cli_ && cli_->moveY(y);   }, L"MOVE_Y"); }
//int ArduinoCommCSV::AsyncMove2(double x, double y)
//{
//    return launchReq([&] { return cli_ && cli_->move2(x, y); }, L"MOVE2");
//}
//int ArduinoCommCSV::AsyncStop() { return launchReq([&] { return cli_ && cli_->stop();     }, L"STOP"); }
//int ArduinoCommCSV::AsyncReset() { return launchReq([&] { return cli_ && cli_->reset();    }, L"RESET"); }
//int ArduinoCommCSV::AsyncModeRun() { return launchReq([&] { return cli_ && cli_->modeRun();  }, L"MODE_RUN"); }
//int ArduinoCommCSV::AsyncModeStop() { return launchReq([&] { return cli_ && cli_->modeStop(); }, L"MODE_STOP"); }
//
//// COMPLETE は LF送信→OK/ERRを同期待ち（タイムアウト1s）
//int ArduinoCommCSV::AsyncComplete()
//{
//    return launchReq([&] {
//        if (!core_) return false;
//        auto r = core_->requestOkErr("COMPLETE\n", std::chrono::milliseconds(1000), 1);
//        return r.ok;
//        }, L"COMPLETE");
//}
//
//// ★ 行受信（LF終端） → 色付きログ → UI へ通知（WM_APP_SERIAL_LINE）
//void ArduinoCommCSV::OnLineFromWorker(const std::string& s)
//{
//    // ログ（RX: 青）
//    LogSerial(L"RX", CA2W(s.c_str()), RGB(60, 120, 220));
//
//    if (!hNotify_) return;
//    CString* p = new CString(CA2W(s.c_str()));
//    ::PostMessage(hNotify_, WM_APP_SERIAL_LINE, (WPARAM)s.size(), (LPARAM)p);
//}
