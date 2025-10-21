// SimpleSerialStub.h
#pragma once
#include <string>
#include <functional>

class SimpleSerialStub {
public:
    using OnLine = std::function<void(const std::wstring&)>;

    bool open(const std::wstring& /*com*/, uint32_t /*baud*/) { m_open = true; return true; }
    void close() { m_open = false; }
    bool isOpen() const { return m_open; }

    // 送信すると、受信として即エコーバック（疑似）
    bool sendLine(const wchar_t* line) {
        if (m_onLine) m_onLine(std::wstring(line ? line : L""));
        return m_open;
    }

    void setOnLine(OnLine cb) { m_onLine = std::move(cb); }

private:
    bool   m_open = false;
    OnLine m_onLine;
};
