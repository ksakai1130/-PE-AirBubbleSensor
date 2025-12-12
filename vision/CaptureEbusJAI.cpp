// =============================
// File: vision/CaptureEbusJAI.cpp
// =============================

#include "pch.h"
#include "CaptureEbusJAI.h"

#include <cstring>
#include <string>
#include <thread>
#include <iostream>
#include <sstream>

// Pleora / eBUS
#include <PvSystem.h>
#include <PvDevice.h>
#include <PvDeviceGEV.h>
#include <PvStream.h>
#include <PvStreamGEV.h>
#include <PvPipeline.h>
#include <PvBuffer.h>
#include <PvImage.h>
#include <PvResult.h>
#include <PvGenParameter.h>
#include <PvGenCommand.h>

#include <windows.h>

// デバッグ出力用（VS の [出力] ウインドウに出る）
static void DBG(const std::string& s)
{
    OutputDebugStringA(s.c_str());
}

// すごく簡単な wstring → string 変換（ASCII/UTF-8前提）
static std::string Narrow(const std::wstring& ws)
{
    return std::string(ws.begin(), ws.end());
}

// ========================================================
// デバイスオープン補助
// ========================================================

static PvDevice* OpenDeviceByIP(const std::wstring& ip)
{
    PvResult r;
    PvDevice* dev = PvDevice::CreateAndConnect(Narrow(ip).c_str(), &r);
    return (r.IsOK() ? dev : nullptr);
}

static PvDevice* DiscoverAndOpen(const std::wstring& uid_or_ip)
{
    // ドットを含むなら IP と見なす
    if (uid_or_ip.find(L'.') != std::wstring::npos)
        return OpenDeviceByIP(uid_or_ip);

    const std::string want = Narrow(uid_or_ip);

    PvSystem sys;
    sys.Find();

    for (uint32_t i = 0; i < sys.GetInterfaceCount(); ++i)
    {
        const PvInterface* itf = sys.GetInterface(i);
        for (uint32_t j = 0; j < itf->GetDeviceCount(); ++j)
        {
            const PvDeviceInfo* di = itf->GetDeviceInfo(j);
            if (!di) continue;

            const char* uid = di->GetUniqueID().GetAscii();
            if (want.empty() || (uid && want == std::string(uid)))
            {
                PvResult r;
                PvDevice* dev = PvDevice::CreateAndConnect(di, &r);
                if (r.IsOK())
                    return dev;
            }
        }
    }
    return nullptr;
}

// ========================================================
// 公開 API
// ========================================================

bool CaptureEbusJAI::init(const std::wstring& ip_or_uid,
    int payloadBuffers)
{
    // 念のため初期状態に
    dev_ = nullptr;
    strm_ = nullptr;
    pipe_ = nullptr;
    payloadSize_ = 0;
    acqStarted_ = false;

    // --- Device オープン（IP または UID）---
    dev_ = DiscoverAndOpen(ip_or_uid);
    if (!dev_)
    {
        std::cerr << "[CaptureEbusJAI] DiscoverAndOpen 失敗\n";
        return false;
    }

    // GigE 専用（JAI の想定）なので PvDeviceGEV にキャスト
    PvDeviceGEV* devGEV = dynamic_cast<PvDeviceGEV*>(dev_);
    if (!devGEV)
    {
        std::cerr << "[CaptureEbusJAI] PvDeviceGEV への dynamic_cast 失敗\n";
        PvDevice::Free(dev_);
        dev_ = nullptr;
        return false;
    }

    // --- Stream オープン（GEV の IP へ）---
    PvResult r;
    strm_ = PvStream::CreateAndOpen(devGEV->GetIPAddress(), &r);
    if (!strm_ || !r.IsOK())
    {
        std::cerr << "[CaptureEbusJAI] Stream CreateAndOpen 失敗: "
            << r.GetCodeString().GetAscii() << "\n";
        PvDevice::Free(dev_);
        dev_ = nullptr;
        return false;
    }

    // --- Payload size ---
    payloadSize_ = dev_->GetPayloadSize();

    // --- Pipeline 構築 ---
    pipe_ = new PvPipeline(strm_);
    pipe_->SetBufferCount(payloadBuffers);
    pipe_->SetBufferSize(payloadSize_);

    r = pipe_->Start();
    if (!r.IsOK())
    {
        std::cerr << "[CaptureEbusJAI] PvPipeline::Start 失敗: "
            << r.GetCodeString().GetAscii() << "\n";
        delete pipe_;
        pipe_ = nullptr;

        strm_->Close();
        PvStream::Free(strm_);
        strm_ = nullptr;

        dev_->Disconnect();
        PvDevice::Free(dev_);
        dev_ = nullptr;
        return false;
    }

    // --- StreamDestination 設定（GigE Vision 必須）---
    if (auto sgev = dynamic_cast<PvStreamGEV*>(strm_))
    {
        PvResult sr = devGEV->SetStreamDestination(
            sgev->GetLocalIPAddress(),
            sgev->GetLocalPort());
        if (!sr.IsOK())
        {
            std::cerr << "[CaptureEbusJAI] SetStreamDestination 失敗: "
                << sr.GetCodeString().GetAscii() << "\n";

            pipe_->Stop();
            delete pipe_;
            pipe_ = nullptr;

            strm_->Close();
            PvStream::Free(strm_);
            strm_ = nullptr;

            dev_->Disconnect();
            PvDevice::Free(dev_);
            dev_ = nullptr;
            return false;
        }
    }

    // ★ここでは GenICam 設定は一切いじらない★
    //   - Exposure / Gain / Auto / PixelFormat / TriggerSource など
    //   - 全てカメラ本体に保存されている設定に従う

    // Acquisition 開始
    if (!startAcquisition())
    {
        std::cerr << "[CaptureEbusJAI] startAcquisition 失敗\n";
        shutdown();
        return false;
    }

    return true;
}

bool CaptureEbusJAI::startAcquisition()
{
    if (acqStarted_) return true;
    if (!dev_) return false;

    // Stream Enable（GigE/U3V 共通 API）
    dev_->StreamEnable();

    // GenICam の AcquisitionStart コマンド実行
    PvGenParameterArray* p = dev_->GetParameters();
    if (auto acqStart = dynamic_cast<PvGenCommand*>(p->Get("AcquisitionStart")))
    {
        PvResult r = acqStart->Execute();
        if (r.IsOK())
        {
            acqStarted_ = true;
            return true;
        }
        else
        {
            std::cerr << "[CaptureEbusJAI] AcquisitionStart 失敗: "
                << r.GetCodeString().GetAscii() << "\n";
        }
    }
    else
    {
        std::cerr << "[CaptureEbusJAI] AcquisitionStart ノードが見つかりません\n";
    }
    return false;
}

void CaptureEbusJAI::stopAcquisition()
{
    if (!acqStarted_ || !dev_) return;

    PvGenParameterArray* p = dev_->GetParameters();
    if (auto acqStop = dynamic_cast<PvGenCommand*>(p->Get("AcquisitionStop")))
    {
        acqStop->Execute();
    }
    dev_->StreamDisable();

    acqStarted_ = false;
}

bool CaptureEbusJAI::grab(ImageGray& out, uint32_t timeout_ms)
{
    // パイプライン方式なので、dev_/strm_/pipe_/acqStarted_ が全部有効じゃないとダメ
    if (!dev_ || !strm_ || !pipe_ || !acqStarted_)
    {
        DBG("[eBUS-grab] invalid state (dev/strm/pipe/acq)\n");
        return false;
    }

    // ========= 1) ソフトトリガ =========
    // ※ここで TriggerSoftware を投げる前提として、
    //   カメラ側を「TriggerMode=On / TriggerSource=Software」に保存しておいてください。
    DBG("[eBUS-grab] TriggerSoftware...\n");

    // ★1: dev_ が有効かチェック
    if (dev_ == nullptr)
    {
        DBG("[eBUS-grab] ERROR: dev_ is null (device not connected?)\n");
        return false;   // 戻り値の型に合わせて適宜
    }
    // ★2: 接続状態を確認（使えるなら）
    if (!dev_->IsConnected())
    {
        DBG("[eBUS-grab] ERROR: device is not connected\n");
        return false;
    }

    auto* params = dev_->GetParameters();
    if (auto trig = dynamic_cast<PvGenCommand*>(params->Get("TriggerSoftware")))
    {
        PvResult tr = trig->Execute();
        std::ostringstream oss;
        oss << "[eBUS-grab] TriggerSoftware exec: "
            << tr.GetCode() << " (" << tr.GetCodeString().GetAscii() << ")\n";
        DBG(oss.str());
    }
    else
    {
        DBG("[eBUS-grab] NO TriggerSoftware command node\n");
        return false;
    }

    // ========= 2) PvPipeline からバッファ取得 =========
    PvBuffer* buffer = nullptr;
    PvResult opRes;
    PvResult r = pipe_->RetrieveNextBuffer(&buffer, timeout_ms, &opRes);

    {
        std::ostringstream oss;
        oss << "[eBUS-grab] RetrieveNextBuffer(timeout=" << timeout_ms << " ms): r="
            << r.GetCode() << " (" << r.GetCodeString().GetAscii() << "), "
            << "opRes=" << opRes.GetCode() << " (" << opRes.GetCodeString().GetAscii() << ")\n";
        DBG(oss.str());
    }

    if (!r.IsOK() || !opRes.IsOK() || buffer == nullptr)
    {
        DBG("[eBUS-grab] RetrieveNextBuffer FAILED\n");

        // buffer が来てる場合は一応返却しておく
        if (buffer)
            pipe_->ReleaseBuffer(buffer);

        return false;
    }

    // ========= 3) ペイロードチェック & ImageGray へコピー =========
    DBG("[eBUS-grab] payload type check...\n");

    bool ok = false;

    if (buffer->GetPayloadType() == PvPayloadTypeImage)
    {
        const PvImage* img = buffer->GetImage();
        int w = static_cast<int>(img->GetWidth());
        int h = static_cast<int>(img->GetHeight());

        // ★ JAI Mono8 前提 → 1pixel = 1byte なので stride = width でOK
        int stride = w;

        const uint8_t* src = static_cast<const uint8_t*>(img->GetDataPointer());

        out.width = w;
        out.height = h;
        out.stride = stride;
        out.data.resize(static_cast<size_t>(stride) * h);
        std::memcpy(out.data.data(), src, static_cast<size_t>(stride) * h);

        ok = true;

        std::ostringstream oss;
        oss << "[eBUS-grab] image OK: " << w << " x " << h
            << ", stride=" << stride << "\n";
        DBG(oss.str());
    }
    else
    {
        DBG("[eBUS-grab] payload is NOT image\n");
    }

    // ========= 4) バッファをパイプラインへ返却 =========
    pipe_->ReleaseBuffer(buffer);

    return ok;
}

void CaptureEbusJAI::shutdown()
{
    // Acquisition 停止（AcquisitionStop + StreamDisable）
    stopAcquisition();

    // パイプライン停止
    if (pipe_)
    {
        pipe_->Stop();
        delete pipe_;
        pipe_ = nullptr;
    }

    // ストリーム後始末
    if (strm_)
    {
        strm_->Close();
        PvStream::Free(strm_);
        strm_ = nullptr;
    }

    // デバイス切断
    if (dev_)
    {
        dev_->Disconnect();
        PvDevice::Free(dev_);
        dev_ = nullptr;
    }

    payloadSize_ = 0;
    acqStarted_ = false;
}
