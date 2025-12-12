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

bool ArduinoCommCSV::Open(const std::wstring& port, uint32_t baud, HWND hwndNotify)
{
    m_hwnd = hwndNotify;
    m_isOpen = true;

    // どのポート・ボーレートで開いたかログに出す
    CString msg;
    msg.Format(L"OPEN (stub) Port=%s, Baud=%u", port.c_str(), baud);
    LogSerial(L"SER", msg, RGB(0, 150, 0));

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
int ArduinoCommCSV::launchReq(const wchar_t* name)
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

int ArduinoCommCSV::AsyncHome() { return launchReq(L"HOME"); }
int ArduinoCommCSV::AsyncMoveX(double /*x*/) { return launchReq(L"MOVE_X"); }
int ArduinoCommCSV::AsyncMoveY(double /*y*/) { return launchReq(L"MOVE_Y"); }
int ArduinoCommCSV::AsyncMove2(double /*x*/, double /*y*/) { return launchReq(L"MOVE2"); }
int ArduinoCommCSV::AsyncStop() { return launchReq(L"STOP"); }
int ArduinoCommCSV::AsyncReset() { return launchReq(L"RESET"); }
int ArduinoCommCSV::AsyncModeRun() { return launchReq(L"MODE,RUN"); }
int ArduinoCommCSV::AsyncModeStop() { return launchReq(L"MODE,STOP"); }
int ArduinoCommCSV::AsyncComplete() { return launchReq(L"COMPLETE"); }

void ArduinoCommCSV::OnLineFromWorker(const std::string& lineUtf8)
{
    CStringW w(CA2W(lineUtf8.c_str()));
    LogSerial(L"RX", w, RGB(60, 120, 220));
    if (!m_hwnd) return;
    auto* p = new CString(w);
    ::PostMessage(m_hwnd, WM_APP_SERIAL_LINE, (WPARAM)w.GetLength(), (LPARAM)p);
}
