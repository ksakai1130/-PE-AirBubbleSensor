// pc_serial_csv_v1_1.cpp
#include "pch.h"
/*
  PC template for CSV Protocol (MFC/Win32 friendly), v1.1
  - Commands per spec: HOME / MOVE_ABS,X,<mm> / MOVE_ABS,Y,<mm> / MOVE2_ABS,<x>,<y> / STOP / RESET / MODE,RUN|STOP / GET,STATUS
  - Responses: DONE,* / OK / ERR,* / EVENT,* / STATUS,...
*/

#ifndef NOMINMAX              // ★警告(C4005)回避
#define NOMINMAX
#endif
#include <windows.h>
#include <string>
#include <vector>
#include <deque>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <atomic>
#include <chrono>
#include <functional>
#include <cstdio>
#include <cstdint>
#include <algorithm>

// ===== 低レベル・シリアルクライアント =====
class SerialLineClient {
public:
    using OnLine = std::function<void(const std::string&)>;
    SerialLineClient() = default;
    ~SerialLineClient() { close(); }

    bool open(const std::wstring& comName, uint32_t baud = 115200);
    void close();
    DWORD lastError() const { return lastError_; }

    void setOnLine(OnLine cb) { onLine_ = std::move(cb); }
    bool writeLine(const std::string& line);

    struct WaitResult { bool ok; std::string line; std::string reason; };
    WaitResult waitForAnyPrefix(const std::vector<std::string>& prefixes, std::chrono::milliseconds timeout);
    WaitResult requestOne(const std::vector<std::string>& expectPrefixes, const std::string& sendLine, std::chrono::milliseconds timeout);
    WaitResult requestOkErr(const std::string& sendLine, std::chrono::milliseconds perTryTimeout, int retries = 1);

    bool tryPop(std::string& out);

private:
    static std::wstring normalizePortName(const std::wstring& in) {
        if (in.rfind(L"\\\\.\\", 0) == 0) return in;
        if (in.rfind(L"COM", 0) == 0)     return L"\\\\.\\" + in;
        return in;
    }

    void cleanupEvents() {
        if (ovRead_.hEvent) { CloseHandle(ovRead_.hEvent);  ovRead_.hEvent = nullptr; }
        if (ovWrite_.hEvent) { CloseHandle(ovWrite_.hEvent); ovWrite_.hEvent = nullptr; }
    }

    void flushOld() { std::scoped_lock lk(mx_); lines_.clear(); }

    std::pair<bool, std::string> popMatching(const std::vector<std::string>& prefixes) {
        std::scoped_lock lk(mx_);
        for (auto it = lines_.begin(); it != lines_.end(); ++it) {
            if (startsWithAny(*it, prefixes)) {
                std::string s = std::move(*it);
                lines_.erase(it);
                return { true, s };
            }
        }
        return { false, {} };
    }

    bool hasMatchingUnsafe(const std::vector<std::string>& prefixes) {
        for (auto& s : lines_) if (startsWithAny(s, prefixes)) return true;
        return false;
    }
    std::string popMatchingUnsafe(const std::vector<std::string>& prefixes) {
        for (auto it = lines_.begin(); it != lines_.end(); ++it) {
            if (startsWithAny(*it, prefixes)) {
                std::string s = std::move(*it);
                lines_.erase(it);
                return s;
            }
        }
        return {};
    }

    static bool startsWith(const std::string& s, const std::string& p) {
        if (p.size() > s.size()) return false;
        return std::equal(p.begin(), p.end(), s.begin());
    }
    static bool startsWithAny(const std::string& s, const std::vector<std::string>& ps) {
        for (auto& p : ps) if (startsWith(s, p)) return true;
        return false;
    }

    void rxLoop();

    void feedBytes(const char* data, size_t n) {
        size_t i = 0;
        while (i < n) {
            char c = data[i++];
            if (c == '\n') {
                std::string line;
                {
                    std::scoped_lock lk(mx_);
                    line.assign(buf_.begin(), buf_.end());
                    while (!line.empty() && (line.back() == '\r' || line.back() == '\n'))
                        line.pop_back();
                    buf_.clear();
                    lines_.push_back(line);
                }
                cv_.notify_all();
                if (onLine_) onLine_(line);
            }
            else {
                std::scoped_lock lk(mx_);
                buf_.push_back(c);
                if (buf_.size() > 65536u) buf_.clear();
            }
        }
    }

    // ===== スタブ関連 =====
    void pushLine(const std::string& line);
    void emulateArduino(const std::string& lineRaw);

private:
    HANDLE handle_ = INVALID_HANDLE_VALUE;
    OVERLAPPED ovRead_{}, ovWrite_{};
    std::thread rxThread_{};
    std::atomic<bool> stopFlag_{ false };
    DWORD lastError_ = 0;

    bool isStub_ = false;          // ★ STUBモードフラグ

    // 簡易エミュレーション用ステータス（必要なら拡張可）
    double stubX_ = 0.0;
    double stubY_ = 0.0;
    bool   stubHomed_ = false;
    bool   stubRun_ = false;

    std::mutex mx_;
    std::condition_variable cv_;
    std::deque<std::string> lines_;
    std::string buf_;
    OnLine onLine_;
};

bool SerialLineClient::open(const std::wstring& comName, uint32_t baud) {
    close();

    // ★ STUB 判定：Port=STUB のときは仮想Arduinoモード
    if (comName == L"STUB") {
        isStub_ = true;
        handle_ = INVALID_HANDLE_VALUE;
        stopFlag_ = false;
        lastError_ = 0;

        // スタブ状態初期化
        stubX_ = 0.0;
        stubY_ = 0.0;
        stubHomed_ = false;
        stubRun_ = false;

        return true;
    }

    isStub_ = false;

    std::wstring dev = normalizePortName(comName);

    HANDLE h = CreateFileW(dev.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED, nullptr);
    if (h == INVALID_HANDLE_VALUE) { lastError_ = GetLastError(); return false; }

    DCB dcb{}; dcb.DCBlength = sizeof(DCB);
    if (!GetCommState(h, &dcb)) { lastError_ = GetLastError(); CloseHandle(h); return false; }
    dcb.BaudRate = baud; dcb.ByteSize = 8; dcb.Parity = NOPARITY; dcb.StopBits = ONESTOPBIT;
    dcb.fBinary = TRUE; dcb.fParity = FALSE;
    dcb.fOutxCtsFlow = FALSE; dcb.fOutxDsrFlow = FALSE;
    dcb.fDtrControl = DTR_CONTROL_ENABLE; dcb.fRtsControl = RTS_CONTROL_ENABLE;
    if (!SetCommState(h, &dcb)) { lastError_ = GetLastError(); CloseHandle(h); return false; }

    COMMTIMEOUTS to{};
    to.ReadIntervalTimeout = MAXDWORD;
    if (!SetCommTimeouts(h, &to)) { lastError_ = GetLastError(); CloseHandle(h); return false; }

    SetupComm(h, 1u << 15, 1u << 15);
    PurgeComm(h, PURGE_RXABORT | PURGE_RXCLEAR | PURGE_TXABORT | PURGE_TXCLEAR);

    ovRead_.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    ovWrite_.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!ovRead_.hEvent || !ovWrite_.hEvent) { lastError_ = GetLastError(); CloseHandle(h); cleanupEvents(); return false; }

    handle_ = h;
    stopFlag_ = false;
    rxThread_ = std::thread([this] { rxLoop(); });
    return true;
}

void SerialLineClient::close() {
    stopFlag_ = true;
    if (handle_ != INVALID_HANDLE_VALUE) CancelIoEx(handle_, nullptr);
    if (rxThread_.joinable()) rxThread_.join();
    if (handle_ != INVALID_HANDLE_VALUE) { CloseHandle(handle_); handle_ = INVALID_HANDLE_VALUE; }
    cleanupEvents();
    std::scoped_lock lk(mx_);
    lines_.clear(); buf_.clear();
}

bool SerialLineClient::writeLine(const std::string& line) {
    // ★ STUBモードでは実機には送らずにエミュレーション
    if (isStub_) {
        emulateArduino(line);
        return true;
    }

    if (handle_ == INVALID_HANDLE_VALUE) return false;
    std::string out = line;
    if (out.empty() || out.back() != '\n') out.push_back('\n');

    OVERLAPPED ov = ovWrite_;
    ResetEvent(ov.hEvent);
    DWORD w = 0;

    BOOL ok = WriteFile(handle_, out.data(), (DWORD)out.size(), nullptr, &ov);
    if (!ok) {
        DWORD err = GetLastError();
        if (err != ERROR_IO_PENDING) { lastError_ = err; return false; }
        DWORD rc = WaitForSingleObject(ov.hEvent, INFINITE);
        if (rc != WAIT_OBJECT_0) { lastError_ = GetLastError(); return false; }
        if (!GetOverlappedResult(handle_, &ov, &w, FALSE)) { lastError_ = GetLastError(); return false; }
    }
    else {
        if (!GetOverlappedResult(handle_, &ov, &w, TRUE)) { lastError_ = GetLastError(); return false; }
    }
    return true;
}

SerialLineClient::WaitResult
SerialLineClient::waitForAnyPrefix(const std::vector<std::string>& prefixes, std::chrono::milliseconds timeout) {
    auto deadline = std::chrono::steady_clock::now() + timeout;
    for (;;) {
        if (auto got = popMatching(prefixes); got.first) return { true, got.second, {} };
        std::unique_lock<std::mutex> lk(mx_);
        if (cv_.wait_until(lk, deadline, [&] { return hasMatchingUnsafe(prefixes); })) {
            auto p = popMatchingUnsafe(prefixes);
            return { true, p, {} };
        }
        return { false, {}, "timeout" };
    }
}

SerialLineClient::WaitResult
SerialLineClient::requestOne(const std::vector<std::string>& expectPrefixes, const std::string& sendLine, std::chrono::milliseconds timeout) {
    flushOld();
    if (!writeLine(sendLine)) return { false, {}, "write_failed" };
    return waitForAnyPrefix(expectPrefixes, timeout);
}

SerialLineClient::WaitResult
SerialLineClient::requestOkErr(const std::string& sendLine, std::chrono::milliseconds perTryTimeout, int retries) {
    for (int i = 0; i <= retries; ++i) {
        auto r = requestOne({ "OK", "ERR," }, sendLine, perTryTimeout);
        if (r.ok) return r;
    }
    return { false, {}, "timeout" };
}

bool SerialLineClient::tryPop(std::string& out) {
    std::scoped_lock lk(mx_);
    if (lines_.empty()) return false;
    out = std::move(lines_.front());
    lines_.pop_front();
    return true;
}

void SerialLineClient::rxLoop() {
    const DWORD BUF = 4096; std::vector<char> tmp(BUF);
    for (;;) {
        if (stopFlag_) break;

        DWORD got = 0; OVERLAPPED ov = ovRead_;
        ResetEvent(ov.hEvent);

        BOOL ok = ReadFile(handle_, tmp.data(), BUF, nullptr, &ov);
        if (!ok) {
            DWORD err = GetLastError();
            if (err == ERROR_OPERATION_ABORTED || stopFlag_) break;
            if (err != ERROR_IO_PENDING) { lastError_ = err; std::this_thread::sleep_for(std::chrono::milliseconds(5)); continue; }
            DWORD rc = WaitForSingleObject(ov.hEvent, INFINITE);
            if (rc != WAIT_OBJECT_0) { if (stopFlag_) break; continue; }
            if (!GetOverlappedResult(handle_, &ov, &got, FALSE)) {
                DWORD e2 = GetLastError();
                if (e2 == ERROR_OPERATION_ABORTED || stopFlag_) break;
                else continue;
            }
        }
        else {
            if (!GetOverlappedResult(handle_, &ov, &got, TRUE)) {
                DWORD e2 = GetLastError();
                if (e2 == ERROR_OPERATION_ABORTED || stopFlag_) break;
                else continue;
            }
        }
        if (got == 0) { std::this_thread::sleep_for(std::chrono::milliseconds(1)); continue; }
        feedBytes(tmp.data(), got);
    }
}

// ===== スタブ用共通処理 =====
void SerialLineClient::pushLine(const std::string& line) {
    {
        std::scoped_lock lk(mx_);
        lines_.push_back(line);
    }
    cv_.notify_all();
    if (onLine_) onLine_(line);
}

void SerialLineClient::emulateArduino(const std::string& lineRaw) {
    // 改行を落とす
    std::string line = lineRaw;
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n'))
        line.pop_back();

    // HOME
    if (line == "HOME") {
        stubX_ = 0.0;
        stubY_ = 0.0;
        stubHomed_ = true;
        pushLine("DONE,HOME");
        return;
    }

    // MOVE_ABS,X,?
    if (line.rfind("MOVE_ABS,X", 0) == 0) {
        double x = stubX_;
        sscanf_s(line.c_str(), "MOVE_ABS,X,%lf", &x);
        stubX_ = x;
        pushLine("DONE,MOVE,X");
        return;
    }

    // MOVE_ABS,Y,?
    if (line.rfind("MOVE_ABS,Y", 0) == 0) {
        double y = stubY_;
        sscanf_s(line.c_str(), "MOVE_ABS,Y,%lf", &y);
        stubY_ = y;
        pushLine("DONE,MOVE,Y");
        return;
    }

    // MOVE2_ABS,x,y
    if (line.rfind("MOVE2_ABS", 0) == 0) {
        double x = stubX_, y = stubY_;
        sscanf_s(line.c_str(), "MOVE2_ABS,%lf,%lf", &x, &y);
        stubX_ = x;
        stubY_ = y;
        pushLine("DONE,MOVE2");
        return;
    }


    // STOP
    if (line == "STOP") {
        pushLine("DONE,STOP");
        return;
    }

    // RESET
    if (line == "RESET") {
        stubX_ = 0.0;
        stubY_ = 0.0;
        stubHomed_ = false;
        stubRun_ = false;
        pushLine("OK");
        return;
    }

    // MODE,RUN / MODE,STOP
    if (line == "MODE,RUN") {
        stubRun_ = true;
        pushLine("EVENT,MODE,RUN");
        return;
    }
    if (line == "MODE,STOP") {
        stubRun_ = false;
        pushLine("EVENT,MODE,STOP");
        return;
    }

    // GET,STATUS
    if (line == "GET,STATUS") {
        char buf[128];
        // STATUS,READY(or NOT_HOME),runFlag,x,y のイメージ
        std::snprintf(buf, sizeof(buf),
            "STATUS,%s,%s,%.3f,%.3f",
            stubHomed_ ? "READY" : "NOT_HOME",
            stubRun_ ? "RUN" : "STOP",
            stubX_, stubY_);
        pushLine(buf);
        return;
    }

    // 不明コマンド
    pushLine("ERR,UNKNOWN_CMD");
}

// ===== Arduino CSV ラッパ =====
struct ArduinoCsvClient {
    SerialLineClient& s;
    using ms = std::chrono::milliseconds;

    bool home(ms to = ms(30000)) {
        if (this == nullptr) return false;
        auto r = s.requestOne({ "DONE,HOME", "ERR," }, "HOME", to);
        return r.ok && r.line.rfind("ERR,", 0) != 0;
    }
    bool moveX(double x, ms to = ms(20000)) {
        if (this == nullptr) return false;
        char b[64]; std::snprintf(b, sizeof(b), "MOVE_ABS,X,%.3f", x);
        auto r = s.requestOne({ "DONE,MOVE,X", "ERR," }, b, to);
        return r.ok && r.line.rfind("ERR,", 0) != 0;
    }
    bool moveY(double y, ms to = ms(20000)) {
        if (this == nullptr) return false;
        char b[64]; std::snprintf(b, sizeof(b), "MOVE_ABS,Y,%.3f", y);
        auto r = s.requestOne({ "DONE,MOVE,Y", "ERR," }, b, to);
        return r.ok && r.line.rfind("ERR,", 0) != 0;
    }
    bool move2(double x, double y, ms to = ms(20000)) {
        if (this == nullptr) return false;
        char b[64]; std::snprintf(b, sizeof(b), "MOVE2_ABS,%.3f,%.3f", x, y);
        auto r = s.requestOne({ "DONE,MOVE2", "ERR," }, b, to);
        return r.ok && r.line.rfind("ERR,", 0) != 0;
    }
    bool stop(ms to = ms(5000)) {
        if (this == nullptr) return false;
        auto r = s.requestOne({ "DONE,STOP", "ERR," }, "STOP", to);
        return r.ok && r.line.rfind("ERR,", 0) != 0;
    }
    bool reset(ms to = ms(1000)) {
        if (this == nullptr) return false;
        auto r = s.requestOne({ "OK", "ERR," }, "RESET", to);
        return r.ok && r.line == "OK";
    }
    bool modeRun() {
        if (this == nullptr) return false;
        auto r = s.requestOne({ "EVENT,MODE,RUN", "ERR," }, "MODE,RUN", ms(1000));
        return r.ok && r.line.rfind("ERR,", 0) != 0;
    }
    bool modeStop() {
        if (this == nullptr) return false;
        auto r = s.requestOne({ "EVENT,MODE,STOP", "ERR," }, "MODE,STOP", ms(1000));
        return r.ok && r.line.rfind("ERR,", 0) != 0;
    }
    SerialLineClient::WaitResult getStatus(ms to = ms(500)) {
        if (this == nullptr) return { false, {}, "no_object" };
        return s.requestOne({ "STATUS," }, "GET,STATUS", to);
    }
};
