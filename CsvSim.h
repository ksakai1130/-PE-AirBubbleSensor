#pragma once
#include <string>
#include <vector>
#include <functional>
#include <thread>
#include <atomic>
#include <deque>
#include <mutex>
#include <condition_variable>

class CsvSim {
public:
    using OnRecv = std::function<void(const wchar_t*)>; // 受信行をUIへ（"<< ..." 表示の体裁で渡す）
    CsvSim();
    ~CsvSim();

    void SetOnRecv(OnRecv cb) { m_onRecv = std::move(cb); }
    void HandleCsv(const wchar_t* line); // ">>"送信の表示＋装置応答生成

    // 任意イベント注入（必要に応じてメニューやボタンから呼ぶ）
    void InjectEstop();
    void InjectErr(const wchar_t* code);
    void InjectAllDone();
    void ClearJobs();

    void Start();
    void Stop();

private:
    enum class State { IDLE, RUN, ESTOP, ERR, BUSY };
    struct Job { std::wstring name; int ms; std::function<void()> fn; };

    std::atomic<State>  m_state{ State::IDLE };
    std::atomic<bool>   m_homed{ false };
    std::atomic<double> m_x{ 0.0 }, m_y{ 0.0 };

    std::thread m_th;
    std::atomic<bool> m_stop{ false };
    std::deque<Job>   m_jobs;
    std::mutex        m_mtx;
    std::condition_variable m_cv;

    OnRecv m_onRecv;

private:
    static const wchar_t* S(State s);
    void Worker();
    void PushJob(const std::wstring& name, int ms, std::function<void()> fn);
    void ReplyStatus();
    void Recv(const wchar_t* s);
};
