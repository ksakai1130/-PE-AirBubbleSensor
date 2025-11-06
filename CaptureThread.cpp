// CaptureThread.cpp
#include "pch.h"        // or "stdafx.h"（プロジェクトに合わせて）
#include "CaptureThread.h"

#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "Ws2_32.lib")

#include <PvSystem.h>
#include <PvDevice.h>
#include <PvDeviceGEV.h>
#include <PvDeviceInfoGEV.h>
#include <PvStream.h>
#include <PvStreamGEV.h>
#include <PvPipeline.h>
#include <PvBuffer.h>
#include <PvImage.h>

#include <string>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <direct.h>   // _mkdir
#include <io.h>       // _access
#include <cerrno>     // errno, EEXIST
#include <chrono>
#include <thread>

// ============ 小物 ============
static CString NowTag()
{
    CTime t = CTime::GetCurrentTime();
    return t.Format(L"%Y%m%d_%H%M%S");
}
static std::string MakeChecksum(const std::string& cmd)
{
    int sum = 0; for (unsigned char c : cmd) sum += c; sum &= 0xFF;
    char buf[4]; _snprintf_s(buf, _TRUNCATE, "%02X", sum);
    return std::string(buf);
}

// 依存無しの再帰的ディレクトリ作成（_mkdir の戻り値を評価して警告を解消）
static bool EnsureDirsA(const std::string& dir)
{
    if (dir.empty()) return false;
    std::string acc;
    for (size_t i = 0; i < dir.size(); ++i) {
        const char ch = dir[i];
        if (ch == '\\' || ch == '/') {
            if (!acc.empty() && _access(acc.c_str(), 0) != 0) {
                if (_mkdir(acc.c_str()) != 0 && errno != EEXIST) {
                    return false;
                }
            }
        }
        acc.push_back(ch);
    }
    if (_access(dir.c_str(), 0) != 0) {
        if (_mkdir(dir.c_str()) != 0 && errno != EEXIST) {
            return false;
        }
    }
    return _access(dir.c_str(), 0) == 0;
}

// PGM保存（Mono8前提：W*H をそのまま書き出す）
static bool SavePGM(const std::string& fullpath, const PvImage* img)
{
    if (!img) return false;
    const uint32_t W = img->GetWidth();
    const uint32_t H = img->GetHeight();
    const uint8_t* src = static_cast<const uint8_t*>(img->GetDataPointer());
    if (!src || W == 0 || H == 0) return false;

    // 親ディレクトリを作成
    size_t pos = fullpath.find_last_of("\\/");
    if (pos != std::string::npos) {
        if (!EnsureDirsA(fullpath.substr(0, pos))) return false;
    }

    std::ofstream ofs(fullpath, std::ios::binary);
    if (!ofs) return false;

    ofs << "P5\n" << W << " " << H << "\n255\n";
    ofs.write(reinterpret_cast<const char*>(src),
        static_cast<std::streamsize>(W) * static_cast<std::streamsize>(H));
    return true;
}


// ============ 低レベル：PD4 TCP クライアント ============
class CCaptureThread::PD4Client
{
public:
    PD4Client() {}
    ~PD4Client() { Close(); }

    bool Connect(const std::string& ip, unsigned short port, int timeoutMs = 5000)
    {
        Close();
        sock_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (sock_ == INVALID_SOCKET) return false;

        setsockopt(sock_, SOL_SOCKET, SO_RCVTIMEO, (char*)&timeoutMs, sizeof(timeoutMs));
        setsockopt(sock_, SOL_SOCKET, SO_SNDTIMEO, (char*)&timeoutMs, sizeof(timeoutMs));

        sockaddr_in addr{}; addr.sin_family = AF_INET; addr.sin_port = htons(port);
        if (inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) != 1) return false;

        if (connect(sock_, (sockaddr*)&addr, sizeof(addr)) != 0) { Close(); return false; }
        return true;
    }

    bool SendAndWait(const std::string& cmdBase, std::string& reply, bool addChecksum, CString* pLog = nullptr)
    {
        std::string cmd = cmdBase;
        if (addChecksum) cmd += MakeChecksum(cmdBase);
        cmd += "\r\n";

        int sent = send(sock_, cmd.data(), (int)cmd.size(), 0);
        if (sent != (int)cmd.size()) return false;

        reply.clear();
        char buf[256]; int total = 0;
        while (true) {
            int n = recv(sock_, buf, sizeof(buf), 0);
            if (n <= 0) return false;
            reply.append(buf, n); total += n;
            const size_t L = reply.size();
            if (L >= 2 && reply[L - 2] == '\r' && reply[L - 1] == '\n') break;
            if (total > 1024) return false;
        }
        if (pLog) *pLog = CString(L"PD4 <= ") + CString(CA2W(reply.c_str()));
        // 例: @??O...\r\n でOK判定（機種に合わせて調整可）
        return (reply.size() >= 4 && reply[3] == 'O');
    }

    void Close()
    {
        if (sock_ != INVALID_SOCKET) { closesocket(sock_); sock_ = INVALID_SOCKET; }
    }

private:
    SOCKET sock_ = INVALID_SOCKET;
};

// ============ 低レベル：eBUS ラッパ ============
class CCaptureThread::CameraSession
{
public:
    PvDevice* dev = nullptr;
    PvStream* stream = nullptr;
    PvPipeline* pipe = nullptr;
    PvGenParameterArray* p = nullptr;

    ~CameraSession() { Close(); }

    bool Open(const std::string& ip, CString& log)
    {
        try {
            static PvSystem sys; sys.Find();

            PvDeviceInfoGEV* di = nullptr;
            for (uint32_t i = 0; i < sys.GetInterfaceCount(); ++i) {
                const PvInterface* itf = sys.GetInterface(i);
                for (uint32_t d = 0; d < itf->GetDeviceCount(); ++d) {
                    auto* info = dynamic_cast<const PvDeviceInfoGEV*>(itf->GetDeviceInfo(d));
                    if (info && ip == info->GetIPAddress().GetAscii()) di = const_cast<PvDeviceInfoGEV*>(info);
                }
            }
            if (!di) { log = L"Camera not found: " + CString(CA2W(ip.c_str())); return false; }

            PvResult r;
            dev = PvDevice::CreateAndConnect(di, &r);
            if (!r.IsOK()) {
                CString msg; msg.Format(L"Connect failed: %S", r.GetCodeString().GetAscii());
                log = msg; return false;
            }

            if (auto* dgev = dynamic_cast<PvDeviceGEV*>(dev)) dgev->NegotiatePacketSize();

            stream = PvStream::CreateAndOpen(di->GetConnectionID(), &r);
            if (!r.IsOK()) { log = L"Open stream failed"; return false; }

            if (auto* dgev = dynamic_cast<PvDeviceGEV*>(dev)) {
                auto* sgev = dynamic_cast<PvStreamGEV*>(stream);
                dgev->SetStreamDestination(sgev->GetLocalIPAddress(), sgev->GetLocalPort());
            }

            p = dev->GetParameters();
            p->GetEnum("PixelFormat")->SetValue("Mono8");
            p->GetEnum("AcquisitionMode")->SetValue("Continuous");
            p->GetEnum("TriggerSelector")->SetValue("FrameStart");
            p->GetEnum("TriggerMode")->SetValue("On");
            p->GetEnum("TriggerSource")->SetValue("Software");

            pipe = new PvPipeline(stream);
            pipe->SetBufferCount(12);
            pipe->SetBufferSize(dev->GetPayloadSize());
            pipe->Start();

            dev->StreamEnable();
            p->GetCommand("AcquisitionStart")->Execute();
            log = L"Camera ready";
            return true;
        }
        catch (...) {
            log = L"Camera Open exception";
            return false;
        }
    }

    bool TriggerAndGrab(PvBuffer*& outBuf, uint32_t timeoutMs = 2000)
    {
        p->GetCommand("TriggerSoftware")->Execute();
        PvResult op; PvResult rr = pipe->RetrieveNextBuffer(&outBuf, timeoutMs, &op);
        return (rr.IsOK() && op.IsOK());
    }

    void Close()
    {
        try {
            if (p) { p->GetCommand("AcquisitionStop")->Execute(); }
            if (dev) dev->StreamDisable();
            if (pipe) { pipe->Stop(); delete pipe; pipe = nullptr; }
            if (stream) { stream->Close(); PvStream::Free(stream); stream = nullptr; }
            if (dev) { dev->Disconnect(); PvDevice::Free(dev); dev = nullptr; }
        }
        catch (...) {
            // swallow
        }
    }
};

// ============ CWinThread 実装 ============
IMPLEMENT_DYNCREATE(CCaptureThread, CWinThread)

CCaptureThread::CCaptureThread() {}
CCaptureThread::~CCaptureThread() {}

CCaptureThread* CCaptureThread::Start(const CaptureConfig& cfg, HWND hOwner)
{
    CCaptureThread* p = (CCaptureThread*)AfxBeginThread(RUNTIME_CLASS(CCaptureThread),
        THREAD_PRIORITY_NORMAL, 0, CREATE_SUSPENDED);
    p->SetConfig(cfg);
    p->SetOwner(hOwner);
    p->ResumeThread();
    return p;
}

BOOL CCaptureThread::InitInstance()
{
    // 停止イベント
    m_hStop = ::CreateEvent(nullptr, TRUE, FALSE, nullptr);

    // WinSock開始
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        PostError(L"WSAStartup failed");
        return FALSE;
    }
    return TRUE;
}

int CCaptureThread::ExitInstance()
{
    if (m_hStop) { ::CloseHandle(m_hStop); m_hStop = nullptr; }
    WSACleanup();
    return (int)CWinThread::ExitInstance();
}

void CCaptureThread::RequestStop()
{
    if (m_hStop) ::SetEvent(m_hStop);
}

bool CCaptureThread::IsStopRequested() const
{
    if (!m_hStop) return false;
    return (::WaitForSingleObject(m_hStop, 0) == WAIT_OBJECT_0);
}

void CCaptureThread::PostLog(const CString& s)
{
    if (!::IsWindow(m_hOwner)) return;
    auto* msg = new CString(s);
    ::PostMessage(m_hOwner, WMU_CAPTURE_LOG, 0, (LPARAM)msg);
}

void CCaptureThread::PostError(const CString& s)
{
    if (!::IsWindow(m_hOwner)) return;
    auto* msg = new CString(s);
    ::PostMessage(m_hOwner, WMU_CAPTURE_ERROR, 0, (LPARAM)msg);
}

int CCaptureThread::Run()
{
    // 出力フォルダ（std::filesystem で作成）
    std::error_code ec;
    std::filesystem::create_directories(m_cfg.outDir, ec);

    CString tag = NowTag();
    if (!DoCapture()) {
        PostError(L"Capture aborted or failed.");
        return -1;
    }
    if (::IsWindow(m_hOwner)) ::PostMessage(m_hOwner, WMU_CAPTURE_DONE, 0, 0);
    return 0;
}

bool CCaptureThread::DoCapture()
{
    // PD4接続
    m_pd4 = new PD4Client();
    if (!m_pd4->Connect(m_cfg.pd4IP, m_cfg.pd4Port, 5000)) {
        PostError(L"PD4 connect failed"); return false;
    }
    // 初期コマンド
    for (auto& c : m_cfg.initCmds) {
        std::string rep; CString l;
        if (!m_pd4->SendAndWait(c, rep, m_cfg.useChecksum, &l)) {
            PostError(L"PD4 init NG: " + CString(CA2W(rep.c_str()))); return false;
        }
        PostLog(l);
    }

    // カメラ接続
    m_cam = new CameraSession();
    CString logCam;
    if (!m_cam->Open(m_cfg.camIP, logCam)) {
        PostError(L"Camera open failed: " + logCam); return false;
    }
    PostLog(logCam);

    // 進捗の全体設計
    int totalStepsPerCycle = 0;
    if (m_cfg.mode == CaptureMode::PS) totalStepsPerCycle = 4;
    else if (m_cfg.mode == CaptureMode::ALLON) totalStepsPerCycle = 1;
    else totalStepsPerCycle = 5; // PS(4)+ALLON(1)

    int progress = 0;
    for (int r = 0; r < m_cfg.repeat && !IsStopRequested(); ++r) {
        CString tag = NowTag() + L"_r" + CString(std::to_wstring(r + 1).c_str());
        int base = r * 100 / std::max(1, m_cfg.repeat); (void)base;

        if (m_cfg.mode == CaptureMode::PS || m_cfg.mode == CaptureMode::BOTH) {
            if (!DoPSCycle(tag, &progress)) break;
        }
        if (IsStopRequested()) break;

        if (m_cfg.mode == CaptureMode::ALLON || m_cfg.mode == CaptureMode::BOTH) {
            if (!DoAllOnShot(tag, &progress)) break;
        }
        if (IsStopRequested()) break;

        // おおまかな進捗通知
        if (::IsWindow(m_hOwner)) ::PostMessage(m_hOwner, WMU_CAPTURE_PROGRESS, (WPARAM)std::min(progress, 100), 0);
    }

    // クローズ
    delete m_cam;  m_cam = nullptr;
    delete m_pd4;  m_pd4 = nullptr;
    return !IsStopRequested();
}

bool CCaptureThread::DoPSCycle(const CString& tag, int* pProgressBase)
{
    const wchar_t* names[4] = { L"ch1", L"ch2", L"ch3", L"ch4" };
    for (int i = 0; i < 4 && !IsStopRequested(); ++i) {
        if (i >= (int)m_cfg.cmdForCh.size()) { PostError(L"cmdForCh not enough"); return false; }

        // PD4: CH点灯
        std::string rep; CString l;
        if (!m_pd4->SendAndWait(m_cfg.cmdForCh[i], rep, m_cfg.useChecksum, &l)) {
            PostError(L"PD4 NG (PS step " + CString(std::to_wstring(i + 1).c_str()) + L"): " + CString(CA2W(rep.c_str())));
            return false;
        }
        PostLog(l);

        // 待ち（µs）
        std::this_thread::sleep_for(std::chrono::microseconds(m_cfg.stabilize_us));

        // カメラ: Trigger → Grab
        PvBuffer* buf = nullptr;
        if (!m_cam->TriggerAndGrab(buf)) {
            PostError(L"Frame timeout (PS step " + CString(std::to_wstring(i + 1).c_str()) + L")");
            return false;
        }

        // 保存
        auto* img = buf->GetImage();
        std::filesystem::path path = std::filesystem::path(m_cfg.outDir) /
            (CStringA(tag).GetString() + std::string("_ps_") + CStringA(names[i]).GetString() + ".pgm");
        if (!SavePGM(path.string(), img))
            PostError(L"Save failed: " + CString(path.wstring().c_str()));
        else
            PostLog(L"Saved: " + CString(path.wstring().c_str()));

        m_cam->pipe->ReleaseBuffer(buf);

        // 進捗更新
        if (pProgressBase && ::IsWindow(m_hOwner)) {
            *pProgressBase = std::min(100, *pProgressBase + 20); // ざっくり5等分（PS4枚で80%）
            ::PostMessage(m_hOwner, WMU_CAPTURE_PROGRESS, (WPARAM)*pProgressBase, 0);
        }
    }
    return true;
}

bool CCaptureThread::DoAllOnShot(const CString& tag, int* pProgressBase)
{
    // 全灯ON
    std::string rep; CString l;
    if (!m_pd4->SendAndWait(m_cfg.cmdAllOn, rep, m_cfg.useChecksum, &l)) {
        PostError(L"PD4 NG (ALL_ON): " + CString(CA2W(rep.c_str())));
        return false;
    }
    PostLog(l);
    std::this_thread::sleep_for(std::chrono::microseconds(m_cfg.allon_us));

    // 撮影
    PvBuffer* buf = nullptr;
    if (!m_cam->TriggerAndGrab(buf)) {
        PostError(L"Frame timeout (ALL_ON)");
        return false;
    }

    // 保存
    auto* img = buf->GetImage();
    std::filesystem::path path = std::filesystem::path(m_cfg.outDir) /
        (CStringA(tag).GetString() + std::string("_allon.pgm"));
    if (!SavePGM(path.string(), img))
        PostError(L"Save failed: " + CString(path.wstring().c_str()));
    else
        PostLog(L"Saved: " + CString(path.wstring().c_str()));

    m_cam->pipe->ReleaseBuffer(buf);

    // 全灯OFF（任意）
    if (!m_cfg.cmdAllOff.empty()) {
        if (!m_pd4->SendAndWait(m_cfg.cmdAllOff, rep, m_cfg.useChecksum, &l)) {
            PostLog(L"ALL_OFF NG (ignored): " + CString(CA2W(rep.c_str())));
        }
        else {
            PostLog(l);
        }
    }

    if (pProgressBase && ::IsWindow(m_hOwner)) {
        *pProgressBase = std::min(100, *pProgressBase + 20); // 残りを100%に寄せるイメージ
        ::PostMessage(m_hOwner, WMU_CAPTURE_PROGRESS, (WPARAM)*pProgressBase, 0);
    }
    return true;
}
