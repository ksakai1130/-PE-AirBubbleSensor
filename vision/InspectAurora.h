#pragma once
#include <cstdint>
#include <string>
#include "InspectionResult.h"

class AuroraInspect {
public:
    // Mono8の生データで受ける想定
    InspectionResult inspectQR_Mono8(const uint8_t* data, int w, int h, int stride);
    InspectionResult inspectSensor_Mono8(const uint8_t* data, int w, int h, int stride,
        int col, int row);
};

// ---- Minimal stub implementation ----
inline InspectionResult AuroraInspect::inspectQR_Mono8(const uint8_t*, int, int, int)
{
    InspectionResult r; r.ok = true; r.score = 1.0; r.note = L"QR OK (stub)"; return r;
}
inline InspectionResult AuroraInspect::inspectSensor_Mono8(const uint8_t*, int, int, int, int col, int row)
{
    InspectionResult r; r.ok = true; r.score = 1.0;
    r.note = L"OK (stub) col=" + std::to_wstring(col) + L" row=" + std::to_wstring(row);
    return r;
}
