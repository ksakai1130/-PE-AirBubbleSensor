// ==========================
// File: motion/GridProgram.cpp
// ==========================
#include "pch.h"
#include "GridProgram.h"
#include <windows.h>
#include <string>


static void waitArrived() { Sleep(50); } // DONE待ちへ差し替え推奨
static void waitForCapture() { Sleep(1000); } // 安定化待ち


static void moveAbs(double x, double y, const std::function<void(const std::wstring&)>& tx)
{
	wchar_t buf[128];
	swprintf(buf, 128, L"MOVE2_ABS,%.3f,%.3f", x, y);
	tx(buf);
	waitArrived();
}


void RunGridProgram(
	const std::function<void(const std::wstring&)>& tx,
	const std::function<InspectionResult(int, int, const wchar_t*)>& cap)
{
	double cx = 0.0, cy = 0.0;


	// ① QR(+20,+20)
	cx += 20.0; cy += 20.0; moveAbs(cx, cy, tx); waitForCapture(); cap(0, 0, L"QR");


	// ② 1-1(+20,+20)
	cx += 20.0; cy += 20.0; moveAbs(cx, cy, tx); waitForCapture(); cap(1, 1, L"1-1");


	const double stepY = +15.0; // 行ピッチ
	const double stepColX = +40.0; // 列送りX
	const double stepColY = -135.0; // 列送りY（行を戻す）
	const int rows = 10, cols = 10;


	// 1列目：1-2
	cy += stepY; moveAbs(cx, cy, tx); waitForCapture(); cap(1, 2, L"1-2");


	// 1列目：1-3 ～ 1-10
	for (int r = 3; r <= rows; ++r) {
		cy += stepY; moveAbs(cx, cy, tx); waitForCapture(); cap(1, r, L"1-*\0");
	}


	// 2-1 ～ 10-10
	for (int c = 2; c <= cols; ++c) {
		cx += stepColX; cy += stepColY; moveAbs(cx, cy, tx); waitForCapture(); cap(c, 1, L"*-1");
		for (int r = 2; r <= rows; ++r) {
			cy += stepY; moveAbs(cx, cy, tx); waitForCapture(); cap(c, r, L"*-*");
		}
	}
}