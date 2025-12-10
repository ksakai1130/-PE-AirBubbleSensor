//// pe_master.cpp
///*
// * pe_master.cpp
// * ----------------------------------------------------------------------------
// * 目的:
// *   - PC(マスター)側の制御ロジック実装をまとめたソース。
// *   - シリアル通信(ASCII CSV, CRLF 終端)、簡易CSVロガー、
// *     状態管理シーケンス(原点復帰→RUN→OCRスタブ→完了/復帰)を内包。
// *   - ★UI側で音声を鳴らす前提。音声関連コードは全削除済み。
// * ----------------------------------------------------------------------------
// */
//
#include "pch.h"
//#include "pe_master.h"
//
//#include <windows.h>
//#include <string>
//#include <vector>
//#include <deque>
//#include <mutex>
//#include <condition_variable>
//#include <thread>
//#include <atomic>
//#include <chrono>
//#include <fstream>
//#include <filesystem>
//#include <cstdio>
//#include <optional>
//#include <functional>
//#include <memory>
//#include <ctime>            // localtime_s 用
//
//namespace pe_master {
//
//    // ====== 共有設定定義 ======
//    namespace cfg {
//        std::wstring kDefaultCom = L"COM3";
//
//        // タイムアウト・ループ設定
//        constexpr int  kMoveTimeoutMs = 30'000;
//        constexpr int  kHomeTimeoutMs = 30'000;
//        constexpr int  kCmdTimeoutMs = 5'000;
//        constexpr int  kPalettes = 10;
//        constexpr int  kWorksPerPalette = 10;
//
//        constexpr bool kOcrImplemented = false;   // 実装前は false
//        constexpr bool kPerWorkTrigger = false;   // 各ワークでSTART要求するなら true
//    }
//
//    // ====== エラー表示（UTF-8/Unicode両対応） ======
//    static inline void handleError(const wchar_t* msg) noexcept
//    {
//        ::MessageBoxW(nullptr, msg ? msg : L"(null)", L"Error", MB_ICONERROR | MB_OK);
//    }
//    static inline void handleError(const std::wstring& msg) noexcept { handleError(msg.c_str()); }
//    static inline void handleError(const char* msgUtf8) noexcept
//    {
//        if (!msgUtf8) { handleError(L"(null)"); return; }
//        int n = ::MultiByteToWideChar(CP_UTF8, 0, msgUtf8, -1, nullptr, 0);
//        if (n <= 0) { handleError(L"(utf8 convert failed)"); return; }
//        std::wstring w(n, L'\0');
//        ::MultiByteToWideChar(CP_UTF8, 0, msgUtf8, -1, w.data(), n);
//        if (!w.empty() && w.back() == L'\0') w.pop_back();
//        handleError(w.c_str());
//    }
//    static inline void handleError(const std::string& msgUtf8) noexcept { handleError(msgUtf8.c_str()); }
//    static inline void handleError(const wchar_t* context, DWORD err) noexcept
//    {
//        LPWSTR buf = nullptr;
//        const DWORD flags =
//            FORMAT_MESSAGE_ALLOCATE_BUFFER |
//            FORMAT_MESSAGE_FROM_SYSTEM |
//            FORMAT_MESSAGE_IGNORE_INSERTS;
//        ::FormatMessageW(flags, nullptr, err, 0, (LPWSTR)&buf, 0, nullptr);
//
//        std::wstring msg = (context ? context : L"Error");
//        msg += L" (code=" + std::to_wstring(err) + L")\r\n";
//        if (buf) { msg += buf; ::LocalFree(buf); }
//        handleError(msg.c_str());
//    }
//    static inline void handleError(const wchar_t* context, HRESULT hr) noexcept
//    {
//        handleError(context, static_cast<DWORD>(hr));
//    }
//
//    // ====== SerialLineClient 取り込み（無ければ最小スタブ） ======
//#if defined(__has_include)
//#  if __has_include("pc_serial_csv_v1_1.h")
//#    include "pc_serial_csv_v1_1.h"
//#    define PE_HAVE_REAL_SERIAL 1
//#  else
//#    define PE_HAVE_REAL_SERIAL 0
//#  endif
//#else
//#  define PE_HAVE_REAL_SERIAL 0
//#endif
//
//#if !PE_HAVE_REAL_SERIAL
//    class SerialLineClient {
//    public:
//        using OnLine = std::function<void(const std::string&)>;
//        bool open(const std::wstring&, uint32_t = 115200) { return true; }
//        void close() {}
//        void setOnLine(OnLine cb) { on_ = std::move(cb); }
//        void writeLine(const std::string&) {}
//        void pump() {}
//    private:
//        OnLine on_;
//    };
//#endif
//
//    // ====== ユーティリティ ======
//    static inline std::string nowIsoMs() {
//        using namespace std::chrono;
//        const auto tp = system_clock::now();
//        const auto t = system_clock::to_time_t(tp);
//        std::tm tm{}; localtime_s(&tm, &t);
//        const auto ms = duration_cast<milliseconds>(tp.time_since_epoch()) % 1000;
//        char buf[64];
//        std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d.%03d",
//            tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
//            tm.tm_hour, tm.tm_min, tm.tm_sec, (int)ms.count());
//        return buf;
//    }
//
//    static inline std::vector<std::string> splitCSV(const std::string& s) {
//        std::vector<std::string> out; std::string cur;
//        for (char c : s) {
//            if (c == ',') { out.emplace_back(cur); cur.clear(); }
//            else if (c == '\r' || c == '\n') { /*skip*/ }
//            else { cur.push_back(c); }
//        }
//        if (!cur.empty()) out.emplace_back(cur);
//        return out;
//    }
//
//    // ====== ロガー（簡易） ======
//    class CSVLogger {
//    public:
//        explicit CSVLogger(const std::wstring& dir = L"logs") {
//            std::filesystem::create_directories(dir);
//            auto ts = nowIsoMs();
//            for (auto& ch : ts) if (ch == ':' || ch == ' ') ch = '_';
//            std::wstring path = dir + L"/session_" + std::wstring(ts.begin(), ts.end()) + L".csv";
//            f_.open(std::filesystem::path(path), std::ios::out | std::ios::binary);
//            if (f_.is_open()) f_ << "time,dir,msg\n";
//        }
//        void tx(const std::string& s) { write("TX", s); }
//        void rx(const std::string& s) { write("RX", s); }
//        void note(const std::string& s) { write("NOTE", s); }
//    private:
//        std::ofstream f_;
//        void write(const char* dir, const std::string& msg) {
//            if (!f_.is_open()) return;
//            f_ << nowIsoMs() << ',' << dir << ',';
//            bool q = msg.find_first_of(",\"\r\n") != std::string::npos;
//            if (q) f_ << '"';
//            for (char c : msg) { if (c == '"') f_ << '"'; f_ << c; }
//            if (q) f_ << '"';
//            f_ << '\n';
//        }
//    };
//
//    // ====== 状態 ======
//    enum class State : int { Idle, Ready, Run, Complete, Error, EStop };
//
//    static inline const char* toStr(State s) {
//        switch (s) {
//        case State::Idle:     return "IDLE";
//        case State::Ready:    return "READY";
//        case State::Run:      return "RUN";
//        case State::Complete: return "COMPLETE";
//        case State::Error:    return "ERROR";
//        case State::EStop:    return "ESTOP";
//        }
//        return "?";
//    }
//    static inline const wchar_t* toJp(State s) {
//        switch (s) {
//        case State::Idle:     return L"待機";
//        case State::Ready:    return L"準備完了";
//        case State::Run:      return L"運転中";
//        case State::Complete: return L"検査終了";
//        case State::Error:    return L"異常";
//        case State::EStop:    return L"非常停止";
//        }
//        return L"?";
//    }
//
//    // ====== Arduino クライアント ======
//    class ArduinoClient {
//    public:
//        using OnAsync = std::function<void(const std::string&)>;
//        bool open(const std::wstring& com, uint32_t baud = 115200) {
//            log_.note("OPEN");
//            if (!ser_.open(com, baud)) { log_.note("OPEN_FAILED"); return false; }
//            ser_.setOnLine([this](const std::string& line) { onLine(line); });
//            rx_ = std::thread([this] { ser_.pump(); });
//            return true;
//        }
//        void close() {
//            ser_.close();
//            if (rx_.joinable()) rx_.join();
//        }
//        void setOnAsync(OnAsync cb) { on_ = std::move(cb); }
//        void sendCsv(const std::string& csv) {
//            log_.tx(csv);
//            ser_.writeLine(csv + "\r\n"); // CRLF 終端
//        }
//        bool waitForPrefix(const std::string& pref, int ms, std::string* out = nullptr) {
//            const auto dl = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
//            std::unique_lock<std::mutex> lk(mx_);
//            for (;;) {
//                for (size_t i = 0; i < q_.size(); ++i) {
//                    if (q_[i].rfind(pref, 0) == 0) {
//                        if (out) *out = q_[i];
//                        q_.erase(q_.begin() + i);
//                        return true;
//                    }
//                }
//                if (cv_.wait_until(lk, dl) == std::cv_status::timeout) return false;
//            }
//        }
//        CSVLogger& logger() { return log_; }
//
//        // UI/テストから受信行を注入
//        void injectRxLine(const std::string& csv) { onLine(csv); }
//
//    private:
//        SerialLineClient ser_;
//        std::thread rx_;
//        CSVLogger log_{};
//        std::mutex mx_; std::condition_variable cv_; std::deque<std::string> q_;
//        OnAsync on_;
//
//        void onLine(std::string line) {
//            while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
//            if (line.empty()) return;
//            log_.rx(line);
//
//            if (on_) {
//                auto t = splitCSV(line);
//                if (!t.empty()) {
//                    const std::string& h = t[0];
//                    if (h == "EVENT" || h == "ERR" || h == "ESTOP" || h == "STATUS" || h == "DONE" || h == "SIM")
//                        on_(line);
//                }
//            }
//            { std::lock_guard<std::mutex> lk(mx_); q_.push_back(line); }
//            cv_.notify_all();
//        }
//    };
//
//    // ====== アプリコントローラ ======
//    class AppController {
//    public:
//        explicit AppController(std::wstring com) : com_(std::move(com)) {}
//        bool init() {
//            if (!ardu_.open(com_)) { return false; }
//            ardu_.setOnAsync([this](const std::string& line) { onAsync(line); });
//            state_.store(State::Idle);
//            return true;
//        }
//        void requestQuit() { quit_.store(true); }
//        void shutdown() { ardu_.close(); }
//
//        // UI から受信行を注入（本番と同じ経路で処理）
//        void InjectRxLine(const std::string& line) { ardu_.injectRxLine(line); }
//
//        void run() {
//            if (!waitAndHome() && !quit_) return;
//            while (!quit_) {
//                if (!waitStartAndEnterRun()) continue;
//                if (!moveToOcrAndReadPalletId()) { handleError("OCR_PALLET"); continue; }
//                if (!processAllWorks()) continue;
//                if (!finishCycle()) { handleError("Finish"); continue; }
//                setState(State::Complete);
//            }
//        }
//
//    private:
//        std::wstring com_;
//        ArduinoClient ardu_;
//        std::atomic<State> state_{ State::Idle };
//        std::atomic<bool>  estop_{ false };
//        std::atomic<bool>  quit_{ false };
//
//        void setState(State s) {
//            state_.store(s);
//            ardu_.logger().note(std::string("STATE,") + toStr(s));
//            std::wstring line = L"[LOG] [STATUS] UI => ";
//            line += toJp(s);
//            line += L"\r\n";
//            ::OutputDebugStringW(line.c_str());
//        }
//
//        void onAsync(const std::string& line) {
//            auto t = splitCSV(line);
//            if (t.empty()) return;
//
//            // SIM コマンドを状態遷移にマップ（音声なし）
//            if (t[0] == "SIM") {
//                if (t.size() >= 2 && t[1] == "ESTOP") {
//                    estop_.store(true); setState(State::EStop); return;
//                }
//                else if (t.size() >= 2 && t[1] == "ERR") {
//                    setState(State::Error); return;
//                }
//                else if (t.size() >= 3 && t[1] == "MODE" && t[2] == "RUN") {
//                    setState(State::Run); return;
//                }
//                else if (t.size() >= 3 && t[1] == "DONE" && t[2] == "COMPLETE") {
//                    setState(State::Complete); return;
//                }
//                // 他の SIM は無視
//                return;
//            }
//
//            // 実機イベント（音声はUI側）
//            if (t[0] == "EVENT" && t.size() >= 3 && t[1] == "MODE" && t[2] == "RUN") {
//                setState(State::Run);
//            }
//            else if (t[0] == "ESTOP" || (t[0] == "EVENT" && t.size() >= 2 && t[1] == "ESTOP")) {
//                estop_.store(true); setState(State::EStop);
//            }
//            else if (t[0] == "ERR") {
//                setState(State::Error);
//            }
//            else if (t[0] == "DONE" && t.size() >= 2 && t[1] == "COMPLETE") {
//                setState(State::Complete);
//            }
//        }
//
//        // 手順
//        bool waitAndHome() {
//            setState(State::Idle);
//            ardu_.logger().note("WAIT HOME (EVENT,BTN,HOME)");
//            if (!ardu_.waitForPrefix("EVENT,BTN,HOME", cfg::kCmdTimeoutMs * 120)) return false;
//            ardu_.sendCsv("HOME");
//            if (!ardu_.waitForPrefix("DONE,HOME", cfg::kHomeTimeoutMs)) return false;
//            setState(State::Ready);
//            return true;
//        }
//        bool waitStartAndEnterRun() {
//            estop_.store(false);
//            ardu_.logger().note("WAIT START (EVENT,BTN,START)");
//            if (!ardu_.waitForPrefix("EVENT,BTN,START", cfg::kCmdTimeoutMs * 120)) return false;
//            ardu_.sendCsv("MODE,RUN");
//            if (!ardu_.waitForPrefix("EVENT,MODE,RUN", cfg::kCmdTimeoutMs)) return false;
//            return true;
//        }
//        bool moveToOcrAndReadPalletId() {
//            if (!moveAbs2(100.0, 0.0, cfg::kMoveTimeoutMs)) return false;
//            auto id = readPalletIdByOCR();
//            if (!id) return false;
//            ardu_.logger().note(std::string("OCR_PALLET,") + *id);
//            return true;
//        }
//        bool processAllWorks() {
//            for (int p = 1; p <= cfg::kPalettes; ++p) {
//                for (int w = 1; w <= cfg::kWorksPerPalette; ++w) {
//                    if (quit_) return false;
//                    if (estop_.load()) return recoverFromEStop();
//
//                    if (cfg::kPerWorkTrigger) {
//                        ardu_.logger().note("WAIT START per WORK");
//                        if (!ardu_.waitForPrefix("EVENT,BTN,START", cfg::kCmdTimeoutMs * 60)) {
//                            handleError("PerWorkStartTimeout"); return false;
//                        }
//                    }
//                    auto xy = workXY(p, w);
//                    if (!moveAbs2(xy.first, xy.second, cfg::kMoveTimeoutMs)) return false;
//
//                    auto r = captureAndOcr(p, w);
//                    if (!r.ok) { setState(State::Error); return recoverFromError(); }
//                }
//            }
//            return true;
//        }
//        bool finishCycle() {
//            if (!home()) return false;
//            ardu_.sendCsv("COMPLETE");
//            if (!ardu_.waitForPrefix("DONE,COMPLETE", cfg::kCmdTimeoutMs)) return false;
//            setState(State::Complete);
//            return true;
//        }
//
//        // 個別
//        bool home() {
//            ardu_.sendCsv("HOME");
//            if (!ardu_.waitForPrefix("DONE,HOME", cfg::kHomeTimeoutMs)) return false;
//            setState(State::Ready);
//            return true;
//        }
//        bool moveAbs2(double x, double y, int timeoutMs) {
//            char buf[128]; std::snprintf(buf, sizeof(buf), "MOVE2_ABS,%.3f,%.3f", x, y);
//            ardu_.sendCsv(buf);
//            if (!ardu_.waitForPrefix("DONE,MOVE2_ABS", timeoutMs)) {
//                ardu_.sendCsv("GET,STATUS");
//                std::string st;
//                if (ardu_.waitForPrefix("STATUS", cfg::kCmdTimeoutMs, &st)) ardu_.logger().note(st);
//                return false;
//            }
//            return true;
//        }
//
//        // OCR（スタブ）
//        std::optional<std::string> readPalletIdByOCR() {
//            if (!cfg::kOcrImplemented) {
//                ardu_.logger().note("OCR_PALLET_SKIPPED");
//                return std::string("PALLET-0001");
//            }
//            return std::nullopt;
//        }
//        struct OcrResult { bool ok; std::string text; double conf; };
//        OcrResult captureAndOcr(int p, int w) {
//            if (!cfg::kOcrImplemented) {
//                char tag[32]; std::snprintf(tag, sizeof(tag), "P%02d-W%02d", p, w);
//                ardu_.logger().note(std::string("OCR_WORK,") + tag + ",TEXT=DUMMY,CONF=1.00");
//                return { true,"DUMMY",1.0 };
//            }
//            return { true,"",1.0 };
//        }
//
//        // 復帰
//        bool recoverFromEStop() {
//            ardu_.logger().note("RECOVER ESTOP");
//            ardu_.sendCsv("RESET");
//            ardu_.waitForPrefix("OK", cfg::kCmdTimeoutMs);
//            if (!home()) return false;
//            ardu_.sendCsv("MODE,RUN");
//            ardu_.waitForPrefix("EVENT,MODE,RUN", cfg::kCmdTimeoutMs);
//            setState(State::Run);
//            return true;
//        }
//        bool recoverFromError() {
//            ardu_.logger().note("RECOVER ERROR");
//            ardu_.sendCsv("RESET");
//            ardu_.waitForPrefix("OK", cfg::kCmdTimeoutMs);
//            if (!home()) return false;
//            setState(State::Ready);
//            return false; // 現サイクル中断
//        }
//
//        // 座標（ダミー）
//        std::pair<double, double> workXY(int p, int w) {
//            return { (p - 1) * 50.0, (w - 1) * 50.0 };
//        }
//    };
//
//    // ====== グローバル制御 ======
//    static std::unique_ptr<AppController> g_app;
//    static std::thread g_thr;
//
//    void Start(const std::wstring& com) {
//        if (g_app) return;
//        g_app = std::make_unique<AppController>(com);
//        if (!g_app->init()) { g_app.reset(); return; }
//        g_thr = std::thread([] { g_app->run(); });
//    }
//    void Stop() {
//        if (!g_app) return;
//        g_app->requestQuit();
//        if (g_thr.joinable()) g_thr.join();
//        g_app->shutdown();
//        g_app.reset();
//    }
//    bool IsRunning() { return (bool)g_app; }
//
//    // 外部公開: UIから1行注入（SIMの [RX] を本番と同じ経路へ流す）
//    void InjectRxLine(const std::string& line) {
//        if (g_app) {
//            g_app->InjectRxLine(line);
//        }
//        else {
//            // 未起動時は無視（音声も状態もここでは扱わない）
//        }
//    }
//
//} // namespace pe_master
