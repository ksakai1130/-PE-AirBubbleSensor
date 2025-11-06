//RunSequence1010.cpp

#include "pch.h"
#include "RunSequence1010.h"

namespace run1010 {

    static inline bool doMoveDXY(const Callbacks& cb, double dx, double dy, const wchar_t* label)
    {
        if (cb.moveDXY) return cb.moveDXY(dx, dy, label);
        bool ok = true;
        if (dx != 0.0 && cb.moveDX) ok = ok && cb.moveDX(dx, label);
        if (dy != 0.0 && cb.moveDY) ok = ok && cb.moveDY(dy, label);
        return ok;
    }
    static inline void logIf(const Callbacks& cb, const wchar_t* s) { if (cb.log) cb.log(s); }

    void Execute(const Callbacks& cb)
    {
        logIf(cb, L"[RUN] Sequence start (10x10, relative)");

        const double Y_NUM = 190.5;      // 列ごとの番号位置までのオフセット（+）
        const double X_STEP = 40.0;       // 列ピッチ（+）
        const double Y_OFF1 = 9.5;        // 番号→1-1 の移動（+）
        const double Y_STEP = 15.0;       // 行ピッチ（+）
        const double Y_BACK = -(Y_OFF1 + 9 * Y_STEP); // 列末→次列の番号位置へ戻す（-144.5）

        // 列 1..10
        for (int col = 1; col <= 10; ++col) {
            if (cb.shouldStop && cb.shouldStop()) break;

            // 列移動（相対）：1列目=+0、以降は +40
            if (col > 1) {
                if (!doMoveDXY(cb, +X_STEP, 0.0, L"MOVE_X,+40")) break;
            }

            // 列の番号位置へ（相対）：1列目=+190.5、以降は -144.5 で戻す
            if (!doMoveDXY(cb, 0.0, (col == 1) ? +Y_NUM : Y_BACK, L"MOVE_Y,toQR")) break;

            // 撮影：ナンバー（QR）
            if (cb.capture) cb.capture(col, 0, L"QR");

            // 行1 へ（+9.5）→ 撮影
            if (!doMoveDXY(cb, 0.0, +Y_OFF1, L"MOVE_Y,+9.5")) break;
            if (cb.capture) cb.capture(col, 1, L"YS");

            // 行2..10：（+15）×9 回 → 撮影
            for (int row = 2; row <= 10; ++row) {
                if (cb.shouldStop && cb.shouldStop()) break;
                if (!doMoveDXY(cb, 0.0, +Y_STEP, L"MOVE_Y,+15")) { col = 11; break; }
                if (cb.capture) cb.capture(col, row, L"YS");
            }
        }

        logIf(cb, L"[RUN] Sequence end");
        if (cb.home) (void)cb.home();
    }

} // namespace run1010

