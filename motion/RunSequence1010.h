//RunSequence1010.h
#pragma once
#include <functional>

namespace run1010 {

    struct Callbacks {
        // 相対移動: ΔX, ΔY を一度に送れる場合はこちらを優先
        std::function<bool(double /*dx*/, double /*dy*/, const wchar_t* /*label*/)> moveDXY;

        // 相対移動: 片軸ずつ（moveDXYが空ならこちらを使用）
        std::function<bool(double /*dx*/, const wchar_t* /*label*/)> moveDX;
        std::function<bool(double /*dy*/, const wchar_t* /*label*/)> moveDY;

        // 撮影要求：列col(1..10), 行row(1..10)。番号(QR)は row=0
        std::function<void(int /*col*/, int /*row*/, const wchar_t* /*tag*/)> capture;

        // 停止判定（非常停止など）
        std::function<bool()> shouldStop;

        // ログ出力（任意）
        std::function<void(const wchar_t* /*msg*/)> log;

        // 完了後のHOME（任意）
        std::function<bool()> home;
    };

    void Execute(const Callbacks& cb);

} // namespace run1010
