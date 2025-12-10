//RunEngine.h

#pragma once
#include <functional>
#include <string>
#include <thread>
#include <deque>
#include <mutex>
#include <condition_variable>
#include <atomic>

#include "vision/CaptureEbusJAI.h"
#include "vision/InspectAurora.h"
#include "motion/RunSequence1010.h"

// UIに通知するためのシグナル
struct RunSignals {
    std::function<void(const std::wstring&)> uiLog;       // テキスト表示
    std::function<void(const std::wstring&)> serialLog;   // 色付き等はUIで
    std::function<void()> onComplete;                     // 走破完了
    std::function<void()> onError;                        // 異常
};

// シリアル送信のためのアダプタ
struct MotionAdapter {
    std::function<void()>      Home;
    std::function<void(double)> MoveX;
    std::function<void(double)> MoveY;
    std::function<void(double, double)> Move2;
    std::function<int()>       getOkSeq;     // 現在のOKシーケンス番号取得
    std::function<bool(int, int)> waitOkSince;// (before, timeout_ms)
    std::function<void()>      postOkForComplete; // COMPLETE相当のOK注入
};

class RunEngine {
public:
    RunEngine();
    ~RunEngine();

    void setSignals(const RunSignals& sig) { m_sig = sig; }
    void setMotion(const MotionAdapter& adp) { m_mtn = adp; }

    bool start();     // カメラ初期化＋スレッド起動
    void stop();      // スレッド停止＋合流

    // ★ 追加：起動時に1回だけカメラ接続を確認する
    bool probeCameraOnStartup();

private:
    struct FrameItem { ImageGray img; int col = 0; int row = 0; std::wstring tag; };

    void inspectorProc();
    void runnerProc();

    bool captureAndQueue(int col, int row, const wchar_t* tag);

private:
    std::atomic<bool> m_running{ false };
    std::atomic<bool> m_stop{ false };

    std::thread m_thrRunner;
    std::thread m_thrInspector;

    std::deque<FrameItem> m_q;
    std::mutex m_mx;
    std::condition_variable m_cv;

    CaptureEbusJAI m_cap;
    AuroraInspect  m_ins;

    RunSignals m_sig;
    MotionAdapter m_mtn;
};
