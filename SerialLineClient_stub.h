#pragma once
#include <string>
#include <functional>

class SerialLineClient {
public:
    using OnLine = std::function<void(const std::wstring&)>;

    bool open(const std::wstring& /*com*/, uint32_t /*baud*/) { m_open = true; return true; }
    void close() { m_open = false; }
    bool isOpen() const { return m_open; }

    bool sendLine(const wchar_t* /*line*/) {
        // 実機が来たら実装（WriteFile 等）
        return m_open;
    }

    void setOnLine(OnLine cb) { m_onLine = std::move(cb); } // 実機受信スレッドから 1行ごとに呼ぶ
private:
    bool  m_open = false;
    OnLine m_onLine;
};
