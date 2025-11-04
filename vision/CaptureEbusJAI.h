// ============================
// File: vision/CaptureEbusJAI.h
// ============================
#pragma once
#include <cstdint>
#include <vector>
#include <string>

struct ImageGray {
    int width = 0;
    int height = 0;
    int stride = 0;
    std::vector<uint8_t> data; // Mono8
};

// JAI + eBUS SDK (GigE Vision) カメラ単発キャプチャ（ソフトトリガ）
class CaptureEbusJAI {
public:
    bool init(const std::wstring& ip_or_uid,
        double exposure_us,
        double gain_db = 0.0,
        int payloadBuffers = 8);

    bool grab(ImageGray& out, uint32_t timeout_ms = 1000);
    void shutdown();

private:
    bool configureGenICam(double exposure_us, double gain_db);
    bool startAcquisition();
    void stopAcquisition();

    class PvDevice* dev_ = nullptr;
    class PvStream* strm_ = nullptr;   // 実体は PvStreamGEV かも
    class PvPipeline* pipe_ = nullptr;

    int  payloadSize_ = 0;
    bool acqStarted_ = false;
};
