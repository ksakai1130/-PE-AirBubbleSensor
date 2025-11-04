#include "pch.h" // または "stdafx.h"
#include "CsvSim.h"
#include <cwctype>
#include <chrono>

using namespace std;

static std::wstring trimws(const std::wstring& s) {
    size_t a = s.find_first_not_of(L" \t\r\n");
    size_t b = s.find_last_not_of(L" \t\r\n");
    if (a == std::wstring::npos) return L"";
    return s.substr(a, b - a + 1);
}
static bool ieq(const std::wstring& a, const std::wstring& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0;i < a.size();++i) if (towupper(a[i]) != towupper(b[i])) return false;
    return true;
}
static std::vector<std::wstring> split_csv(const std::wstring& line) {
    std::vector<std::wstring> out; std::wstring cur; bool q = false;
    for (wchar_t c : line) {
        if (c == L'"') { q = !q; cur.push_back(c); }
        else if (c == L',' && !q) { out.push_back(cur); cur.clear(); }
        else cur.push_back(c);
    }
    out.push_back(cur);
    return out;
}

CsvSim::CsvSim() { Start(); }
CsvSim::~CsvSim() { Stop(); }

void CsvSim::Start() {
    if (m_th.joinable()) return;
    m_stop = false;
    m_th = std::thread(&CsvSim::Worker, this);
}
void CsvSim::Stop() {
    m_stop = true; m_cv.notify_all();
    if (m_th.joinable()) m_th.join();
    ClearJobs();
}

const wchar_t* CsvSim::S(State s) {
    switch (s) {
    case State::IDLE:  return L"IDLE";
    case State::RUN:   return L"RUN";
    case State::ESTOP: return L"ESTOP";
    case State::ERR:   return L"ERR";
    case State::BUSY:  return L"BUSY";
    }
    return L"?";
}

void CsvSim::Recv(const wchar_t* s) {
    if (m_onRecv) m_onRecv(s);
}
void CsvSim::ReplyStatus() {
    std::wstring m = L"<< STATUS,";
    m += S(m_state.load());
    Recv(m.c_str());
}
void CsvSim::PushJob(const std::wstring& name, int ms, std::function<void()> fn) {
    {
        std::lock_guard<std::mutex> lk(m_mtx);
        m_jobs.push_back(Job{ name, ms, std::move(fn) });
    }
    m_cv.notify_one();
}
void CsvSim::ClearJobs() {
    std::lock_guard<std::mutex> lk(m_mtx);
    m_jobs.clear();
}
void CsvSim::Worker() {
    using namespace std::chrono;
    while (!m_stop) {
        Job job; bool has = false;
        {
            std::unique_lock<std::mutex> lk(m_mtx);
            m_cv.wait(lk, [&] { return m_stop || !m_jobs.empty(); });
            if (m_stop) break;
            job = m_jobs.front(); m_jobs.pop_front(); has = true;
        }
        if (!has) continue;
        std::this_thread::sleep_for(milliseconds(job.ms));
        if (m_stop) break;
        try { job.fn(); }
        catch (...) {}
    }
}

void CsvSim::HandleCsv(const wchar_t* line) {
    std::wstring s = trimws(line);
    if (s.empty()) return;

    // 送信表示（TX）
    {
        std::wstring tx = L"<< >> ";
        tx += s;
        Recv(tx.c_str());
    }

    auto f = split_csv(s);
    if (f.empty()) { Recv(L"<< ERR,EMPTY"); return; }
    std::wstring cmd = trimws(f[0]);
    for (auto& ch : cmd) ch = (wchar_t)towupper(ch);

    auto curr = m_state.load();

    if (cmd == L"HOME") {
        m_state = State::BUSY;
        Recv(L"<< OK");
        PushJob(L"HOME", 900, [this]() {
            m_x = 0.0; m_y = 0.0; m_homed = true; m_state = State::IDLE;
            Recv(L"<< DONE,HOME");
            ReplyStatus();
            });
        return;
    }

    if (cmd == L"MOVE_ABS") {
        if (f.size() < 3) { Recv(L"<< ERR,BAD_ARG"); return; }
        std::wstring axis = trimws(f[1]); for (auto& ch : axis) ch = (wchar_t)towupper(ch);
        double v = 0; try { v = std::stod(trimws(f[2])); }
        catch (...) { Recv(L"<< ERR,BAD_ARG"); return; }
        m_state = State::BUSY; Recv(L"<< OK");
        PushJob(L"MOVE", 400, [this, axis, v]() {
            if (axis == L"X") m_x = v;
            else if (axis == L"Y") m_y = v;
            else { m_state = State::ERR; Recv(L"<< ERR,BAD_AXIS"); ReplyStatus(); return; }
            m_state = State::IDLE; Recv(L"<< DONE,MOVE"); ReplyStatus();
            });
        return;
    }

    if (cmd == L"MOVE2_ABS") {
        if (f.size() < 3) { Recv(L"<< ERR,BAD_ARG"); return; }
        double xv = 0, yv = 0; try { xv = std::stod(trimws(f[1])); yv = std::stod(trimws(f[2])); }
        catch (...) { Recv(L"<< ERR,BAD_ARG"); return; }
        m_state = State::BUSY; Recv(L"<< OK");
        PushJob(L"MOVE2", 600, [this, xv, yv]() {
            m_x = xv; m_y = yv; m_state = State::IDLE; Recv(L"<< DONE,MOVE2"); ReplyStatus();
            });
        return;
    }

    if (cmd == L"STOP") {
        ClearJobs(); m_state = State::IDLE; Recv(L"<< OK"); ReplyStatus(); return; // STOPは無音
    }

    if (cmd == L"RESET") {
        ClearJobs(); if (curr == State::ESTOP || curr == State::ERR) m_state = State::IDLE;
        Recv(L"<< OK"); ReplyStatus(); return;
    }

    if (cmd == L"MODE") {
        if (f.size() < 2) { Recv(L"<< ERR,BAD_ARG"); return; }
        std::wstring m = trimws(f[1]); for (auto& ch : m) ch = (wchar_t)towupper(ch);
        if (m == L"RUN") {
            if (curr == State::ESTOP || curr == State::ERR) { Recv(L"<< ERR,LOCKED"); return; }
            m_state = State::RUN; Recv(L"<< OK"); Recv(L"<< PLAY RUN.wav"); ReplyStatus();
            PushJob(L"ALL_DONE", 3000, [this]() {
                if (m_state == State::RUN) {
                    Recv(L"<< EVENT,ALL_DONE");
                    Recv(L"<< PLAY ALL_DONE.wav");
                    m_state = State::IDLE;
                    ReplyStatus();
                }
                });
            return;
        }
        else if (m == L"STOP") {
            ClearJobs(); m_state = State::IDLE; Recv(L"<< OK"); ReplyStatus(); return;
        }
        else {
            Recv(L"<< ERR,BAD_ARG"); return;
        }
    }

    if (cmd == L"GET") {
        if (f.size() >= 2 && ieq(trimws(f[1]), L"STATUS")) ReplyStatus();
        else Recv(L"<< ERR,BAD_ARG");
        return;
    }

    Recv(L"<< ERR,BAD_CMD");
}

void CsvSim::InjectEstop() {
    ClearJobs(); m_state = State::ESTOP;
    Recv(L"<< EVENT,ESTOP"); Recv(L"<< PLAY ESTOP.wav"); ReplyStatus();
}
void CsvSim::InjectErr(const wchar_t* code) {
    ClearJobs(); m_state = State::ERR;
    std::wstring s = L"<< ERR,"; s += code ? code : L"GENERIC";
    Recv(s.c_str()); Recv(L"<< PLAY ERR.wav"); ReplyStatus();
}
void CsvSim::InjectAllDone() {
    Recv(L"<< EVENT,ALL_DONE"); Recv(L"<< PLAY ALL_DONE.wav"); m_state = State::IDLE; ReplyStatus();
}
