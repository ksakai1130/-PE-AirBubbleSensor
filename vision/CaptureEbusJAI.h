// ============================
// File: vision/CaptureEbusJAI.h
// ============================
#pragma once

#include <cstdint>
#include <vector>
#include <string>

struct ImageGray
{
    int width = 0;
    int height = 0;
    int stride = 0;
    std::vector<uint8_t> data; // Mono8
};

// JAI + eBUS SDK (GigE Vision) カメラ単発キャプチャ（ソフトトリガ）
//   ※露光・ゲインなどは「カメラ本体に保存されている設定」をそのまま使う
class CaptureEbusJAI
{
public:
    // ip_or_uid:
    //   L"172.16.180.169" みたいな IP
    //   もしくは UniqueID（空文字なら最初に見つかったカメラ）
    //
    // payloadBuffers:
    //   PvPipeline に積むバッファ数（デフォルト 8）
    bool init(const std::wstring& ip_or_uid,
        int payloadBuffers = 8);

    // timeout_ms: TriggerSoftware してからの待ち時間
    bool grab(ImageGray& out, uint32_t timeout_ms = 2000);

    // 後始末（AcquisitionStop / StreamDisable / Pipeline Stop / Disconnect など）
    void shutdown();

private:
    bool startAcquisition();
    void stopAcquisition();

    class PvDevice* dev_ = nullptr;
    class PvStream* strm_ = nullptr;   // 実体は PvStreamGEV かも
    class PvPipeline* pipe_ = nullptr;

    int  payloadSize_ = 0;
    bool acqStarted_ = false;
};
