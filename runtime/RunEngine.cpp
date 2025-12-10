//RunEngine.cpp

#include "pch.h"
#include "RunEngine.h"
#include "ConfigIni.h" 

RunEngine::RunEngine() {}
RunEngine::~RunEngine() { stop(); }

bool RunEngine::probeCameraOnStartup()
{
    // ini からカメラ IP を取得
    std::wstring camIP = ReadIniString(L"Camera", L"IP", L"172.16.180.230");

    if (m_sig.serialLog) {
        std::wstring msg = L"[CHK] Camera connect test -> " + camIP;
        m_sig.serialLog(msg);
    }

    // 一度だけ初期化して、すぐシャットダウンする簡易テスト
    // カメラ本体の設定（露光・ゲインなど）をそのまま使用する
    if (!m_cap.init(camIP, 20)) {
        if (m_sig.serialLog)  m_sig.serialLog(L"[NG ] Camera connect FAILED");
        if (m_sig.uiLog)      m_sig.uiLog(L"[ERR] Camera connect failed (startup)");
        return false;
    }


    m_cap.shutdown();

    if (m_sig.serialLog)
        m_sig.serialLog(L"[OK ] Camera connect OK");

    return true;
}

bool RunEngine::start()
{
    if (m_running.exchange(true)) return true;
    m_stop = false;

    // ★ ini からカメラ IP を取得（なければデフォルト）
    std::wstring camIP = ReadIniString(L"Camera", L"IP", L"172.16.180.230");

    // ★ どのカメラに接続するかをシリアルログに出す
    if (m_sig.serialLog)
    {
        std::wstring msg = L"[CFG] Camera IP = " + camIP;
        m_sig.serialLog(msg);
    }

    // カメラ初期化（露光・ゲインはカメラ内部設定をそのまま使用）
    if (!m_cap.init(camIP, 20))
    {
        if (m_sig.uiLog) m_sig.uiLog(L"[ERR] Camera init failed");
        m_running = false;
        return false;
    }


    m_thrInspector = std::thread(&RunEngine::inspectorProc, this);
    m_thrRunner = std::thread(&RunEngine::runnerProc, this);
    return true;
}


void RunEngine::stop()
{
    if (!m_running.exchange(false)) return;
    m_stop = true; m_cv.notify_all();
    if (m_thrRunner.joinable()) m_thrRunner.join();
    if (m_thrInspector.joinable()) m_thrInspector.join();
    m_cap.shutdown();
}

void RunEngine::inspectorProc()
{
    while (!m_stop) {
        FrameItem item;
        {
            std::unique_lock<std::mutex> lk(m_mx);
            m_cv.wait(lk, [&] { return m_stop || !m_q.empty(); });
            if (m_stop && m_q.empty()) break;
            item = std::move(m_q.front()); m_q.pop_front();
        }
        if (item.tag == L"QR") {
            auto r = m_ins.inspectQR_Mono8(item.img.data.data(), item.img.width, item.img.height, item.img.stride);
            (void)r;
        }
        else {
            auto r = m_ins.inspectSensor_Mono8(item.img.data.data(), item.img.width, item.img.height, item.img.stride, item.col, item.row);
            (void)r;
        }
    }
}

bool RunEngine::captureAndQueue(int col, int row, const wchar_t* tag)
{
    ImageGray img;
    if (!m_cap.grab(img, 1200)) {
        if (m_sig.uiLog) m_sig.uiLog(L"[ERR] capture timeout");
        return false;
    }
    {
        std::unique_lock<std::mutex> lk(m_mx);
        constexpr size_t MAX_Q = 60;
        if (m_q.size() >= MAX_Q) m_q.pop_front();
        m_q.push_back(FrameItem{ std::move(img), col, row, tag });
    }
    m_cv.notify_one();
    return true;
}

void RunEngine::runnerProc()
{
    run1010::Callbacks cb;
    cb.moveDXY = [&](double dx, double dy, const wchar_t* label)->bool {
        if (m_sig.serialLog) {
            CString log; log.Format(L"MOVE2_REL,%.3f,%.3f (%s)", dx, dy, label ? label : L"");
            m_sig.serialLog((LPCWSTR)log);
        }
        int before = m_mtn.getOkSeq ? m_mtn.getOkSeq() : 0;
        if (m_mtn.Move2) m_mtn.Move2(dx, dy);
        return m_mtn.waitOkSince ? m_mtn.waitOkSince(before, 5000) : true;
        };
    cb.moveDX = [&](double dx, const wchar_t* label)->bool {
        if (m_sig.serialLog) {
            CString log; log.Format(L"MOVE_X,%.3f (%s)", dx, label ? label : L"");
            m_sig.serialLog((LPCWSTR)log);
        }
        int before = m_mtn.getOkSeq ? m_mtn.getOkSeq() : 0;
        if (m_mtn.MoveX) m_mtn.MoveX(dx);
        return m_mtn.waitOkSince ? m_mtn.waitOkSince(before, 5000) : true;
        };
    cb.moveDY = [&](double dy, const wchar_t* label)->bool {
        if (m_sig.serialLog) {
            CString log; log.Format(L"MOVE_Y,%.3f (%s)", dy, label ? label : L"");
            m_sig.serialLog((LPCWSTR)log);
        }
        int before = m_mtn.getOkSeq ? m_mtn.getOkSeq() : 0;
        if (m_mtn.MoveY) m_mtn.MoveY(dy);
        return m_mtn.waitOkSince ? m_mtn.waitOkSince(before, 5000) : true;
        };
    cb.capture = [&](int c, int r, const wchar_t* tag) { (void)captureAndQueue(c, r, tag); };
    cb.shouldStop = [&]() { return m_stop.load(); };
    cb.log = [&](const wchar_t* s) { if (m_sig.uiLog) m_sig.uiLog(s ? s : L""); };
    cb.home = [&]()->bool {
        if (m_sig.serialLog) m_sig.serialLog(L"HOME");
        int before = m_mtn.getOkSeq ? m_mtn.getOkSeq() : 0;
        if (m_mtn.Home) m_mtn.Home();
        return m_mtn.waitOkSince ? m_mtn.waitOkSince(before, 10000) : true;
        };

    run1010::Execute(cb);

    // 完了：COMPLETE 相当のOK注入
    if (m_mtn.postOkForComplete) m_mtn.postOkForComplete();
    if (m_sig.onComplete) m_sig.onComplete();

    m_stop = true; m_cv.notify_all();
}
