// =============================
// File: vision/CaptureEbusJAI.cpp
// =============================

#include "pch.h" 
#include "CaptureEbusJAI.h"

#include <cstring>
#include <string>

// Pleora / eBUS
#include <PvSystem.h>
#include <PvDevice.h>
#include <PvDeviceGEV.h>
#include <PvStream.h>
#include <PvStreamGEV.h>
#include <PvPipeline.h>
#include <PvBuffer.h>
#include <PvResult.h>
#include <PvGenParameter.h>
#include <PvGenEnum.h>
#include <PvGenFloat.h>
#include <PvGenCommand.h>

// すごく簡単な wstring → string 変換（ASCII/UTF-8前提）
static std::string Narrow(const std::wstring& ws) {
    return std::string(ws.begin(), ws.end());
}

// --- デバイスオープン補助 ---
static PvDevice* OpenDeviceByIP(const std::wstring& ip)
{
    PvResult r;
    PvDevice* dev = PvDevice::CreateAndConnect(Narrow(ip).c_str(), &r);
    return (r.IsOK() ? dev : nullptr);
}

static PvDevice* DiscoverAndOpen(const std::wstring& uid_or_ip)
{
    // ドットを含むなら IP と見なす
    if (uid_or_ip.find(L'.') != std::wstring::npos) return OpenDeviceByIP(uid_or_ip);

    const std::string want = Narrow(uid_or_ip);

    PvSystem sys; sys.Find();
    for (uint32_t i = 0; i < sys.GetInterfaceCount(); ++i) {
        const PvInterface* itf = sys.GetInterface(i);
        for (uint32_t j = 0; j < itf->GetDeviceCount(); ++j) {
            const PvDeviceInfo* di = itf->GetDeviceInfo(j);
            if (!di) continue;
            const char* uid = di->GetUniqueID().GetAscii();
            if (want.empty() || (uid && want == std::string(uid))) {
                PvResult r; PvDevice* dev = PvDevice::CreateAndConnect(di, &r);
                if (r.IsOK()) return dev;
            }
        }
    }
    return nullptr;
}

// --- 公開API ---
bool CaptureEbusJAI::init(const std::wstring& ip_or_uid, double exposure_us, double gain_db, int payloadBuffers)
{
    dev_ = DiscoverAndOpen(ip_or_uid);
    if (!dev_) return false;

    PvDeviceGEV* devGEV = dynamic_cast<PvDeviceGEV*>(dev_);
    if (!devGEV) return false;

    // Stream open（GEVのIPへ）
    PvResult r;
    strm_ = PvStream::CreateAndOpen(devGEV->GetIPAddress(), &r);
    if (!r.IsOK() || !strm_) return false;

    // Payload size
    payloadSize_ = dev_->GetPayloadSize();

    // Pipeline
    pipe_ = new PvPipeline(strm_);
    pipe_->SetBufferCount(payloadBuffers);
    pipe_->SetBufferSize(payloadSize_);
    r = pipe_->Start();
    if (!r.IsOK()) return false;

    // SetStreamDestination（利用可能なら）
    if (auto sgev = dynamic_cast<PvStreamGEV*>(strm_)) {
        // これらの関数がない SDK もあるため、あれば使う
        // 無ければ単にスキップ（CreateAndOpen で内部的に設定される環境もある）
        devGEV->SetStreamDestination(sgev->GetLocalIPAddress(), sgev->GetLocalPort());
    }

    if (!configureGenICam(exposure_us, gain_db)) return false;
    return startAcquisition();
}

bool CaptureEbusJAI::configureGenICam(double exposure_us, double gain_db)
{
    PvGenParameterArray* p = dev_->GetParameters();

    auto setEnum = [&](const char* name, const char* val)->bool {
        if (auto e = dynamic_cast<PvGenEnum*>(p->Get(name))) return e->SetValue(val).IsOK();
        return false;
        };
    auto setFloat = [&](const char* name, double v)->bool {
        if (auto f = dynamic_cast<PvGenFloat*>(p->Get(name))) return f->SetValue(v).IsOK();
        return false;
        };
    auto execCmd = [&](const char* name)->bool {
        if (auto c = dynamic_cast<PvGenCommand*>(p->Get(name))) return c->Execute().IsOK();
        return false;
        };

    // PixelFormat = Mono8
    if (!setEnum("PixelFormat", "Mono8")) return false;

    // 連続取り込み + ソフトトリガ
    setEnum("AcquisitionMode", "Continuous");
    setEnum("TriggerSelector", "FrameStart");
    setEnum("TriggerMode", "On");
    if (!setEnum("TriggerSource", "Software"))
        setEnum("TriggerSource", "SoftwareTrigger");

    // 露光（μs）/ Gain（dB） 名称の違いに耐性
    if (!setFloat("ExposureTime", exposure_us))
        if (!setFloat("ExposureTimeAbs", exposure_us))
            if (!setFloat("ExposureTimeRaw", exposure_us))
                return false;

    setFloat("Gain", gain_db);
    setFloat("GainRaw", gain_db);

    // 1発打っておく（任意）
    execCmd("TriggerSoftware");
    return true;
}

bool CaptureEbusJAI::startAcquisition()
{
    if (acqStarted_) return true;
    PvGenParameterArray* p = dev_->GetParameters();
    if (auto acqStart = dynamic_cast<PvGenCommand*>(p->Get("AcquisitionStart"))) {
        if (acqStart->Execute().IsOK()) { acqStarted_ = true; return true; }
    }
    return false;
}

void CaptureEbusJAI::stopAcquisition()
{
    if (!acqStarted_) return;
    PvGenParameterArray* p = dev_->GetParameters();
    if (auto acqStop = dynamic_cast<PvGenCommand*>(p->Get("AcquisitionStop"))) {
        acqStop->Execute();
    }
    acqStarted_ = false;
}

bool CaptureEbusJAI::grab(ImageGray& out, uint32_t timeout_ms)
{
    if (!dev_ || !strm_ || !pipe_ || !acqStarted_) return false;

    // ソフトトリガ
    if (auto trig = dynamic_cast<PvGenCommand*>(dev_->GetParameters()->Get("TriggerSoftware"))) {
        trig->Execute();
    }

    PvBuffer* buffer = nullptr;
    PvResult opRes;
    PvResult r = strm_->RetrieveBuffer(&buffer, &opRes, timeout_ms);
    if (!r.IsOK() || !opRes.IsOK() || buffer == nullptr) return false;

    bool ok = false;
    if (buffer->GetPayloadType() == PvPayloadTypeImage) {
        const PvImage* img = buffer->GetImage();
        int w = static_cast<int>(img->GetWidth());
        int h = static_cast<int>(img->GetHeight());

        // SDK によっては GetStride / GetBytesPerLine がない → Mono8 前提で w を stride に
        int stride = w;
        // もし環境に GetBytesPerLine があるなら、次の1行を有効化:
        // stride = static_cast<int>(img->GetBytesPerLine());

        const uint8_t* src = static_cast<const uint8_t*>(img->GetDataPointer());
        out.width = w; out.height = h; out.stride = stride;
        out.data.resize(static_cast<size_t>(stride) * h);
        std::memcpy(out.data.data(), src, static_cast<size_t>(stride) * h);
        ok = true;
    }

    strm_->QueueBuffer(buffer); // バッファを戻す
    return ok;
}

void CaptureEbusJAI::shutdown()
{
    stopAcquisition();
    if (pipe_) { pipe_->Stop(); delete pipe_;  pipe_ = nullptr; }
    if (strm_) { strm_->Close(); PvStream::Free(strm_); strm_ = nullptr; }
    if (dev_) { dev_->Disconnect(); PvDevice::Free(dev_); dev_ = nullptr; }
    payloadSize_ = 0; acqStarted_ = false;
}
