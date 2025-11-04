#pragma once
#include <string>

struct InspectionResult {
    bool ok = true;
    double score = 0.0;
    std::wstring note; // NG理由や補足
};
