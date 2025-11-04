// =========================
// File: motion/GridProgram.h
// =========================
#pragma once
#include <functional>
#include <string>
#include "../vision/InspectionResult.h"


// 送信と「撮影＋検査」を注入する
void RunGridProgram(
	const std::function<void(const std::wstring&)>& txCsv,
	const std::function<InspectionResult(int col, int row, const wchar_t* tag)>& captureAndInspect
);