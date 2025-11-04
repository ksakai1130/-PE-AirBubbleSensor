#pragma once
#include <functional>
#include <string>

struct CsvOps {
    std::function<bool(const std::wstring& com, uint32_t baud)> Open; // ポートを開く
    std::function<void()>  Close;                                     // ポートを閉じる
    std::function<bool(const std::wstring& line)> Send;               // 1行送信（LF不要）
    std::function<bool()>  IsOpen;                                    // 開いているか
    std::function<void(const std::wstring&)> Log;                     // ログ（UIへ）

    template<class TSim>
    void UseSim(TSim* sim) {
        Open = [this](const std::wstring& com, uint32_t baud) {
            if (Log) Log(L"<< opened " + com + L" (SIM) baud " + std::to_wstring(baud));
            return true;
            };
        Close = [this]() {
            if (Log) Log(L"<< closed (SIM)");
            };
        Send = [sim](const std::wstring& line) {
            sim->HandleCsv(line.c_str());
            return true;
            };
        IsOpen = []() { return true; };
    }

    template<class TSerial>
    void UseSerial(TSerial* ser) {
        Open = [ser](const std::wstring& com, uint32_t baud) { return ser->open(com, baud); };
        Close = [ser]() { ser->close(); };
        Send = [ser](const std::wstring& line) {
            std::wstring s = line; s += L"\n";  // 仕様：LF終端
            return ser->sendLine(s.c_str());
            };
        IsOpen = [ser]() { return ser->isOpen(); };
    }
};
