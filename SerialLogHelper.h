// SerialLogHelper.h
#pragma once
#include <afxwin.h>   // AfxGetMainWnd, CString
#include <atlstr.h>
#include <windows.h>
#include <mutex>
#include <fstream>
#include <string>

// アプリ内ロギング通知（MainFrm が拾えば色付き表示が可能）
#ifndef WM_APP_APPEND_LOG
#define WM_APP_APPEND_LOG (WM_APP + 210) // WP: COLORREF, LP: new CString*("[TAG] message")
#endif

// ===== CSV ミラー出力の内部ヘルパ（このヘッダ内で完結） =====
namespace __seriallog_detail {

    // 1) 今日の日付 "YYYYMMDD"
    inline std::wstring Today()
    {
        SYSTEMTIME st{}; ::GetLocalTime(&st);
        wchar_t buf[16]{};
        swprintf(buf, 16, L"%04u%02u%02u", st.wYear, st.wMonth, st.wDay);
        return buf;
    }

    // 2) タイムスタンプ "YYYY-MM-DD HH:MM:SS.mmm"
    inline std::wstring NowTs()
    {
        SYSTEMTIME st{}; ::GetLocalTime(&st);
        wchar_t buf[64]{};
        swprintf(buf, 64, L"%04u-%02u-%02u %02u:%02u:%02u.%03u",
            st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
        return buf;
    }

    // 3) CSVエスケープ
    inline std::wstring CsvEscape(const std::wstring& s)
    {
        bool need = false;
        for (wchar_t c : s) {
            if (c == L',' || c == L'"' || c == L'\n' || c == L'\r') { need = true; break; }
        }
        if (!need) return s;
        std::wstring r; r.reserve(s.size() + 4); r.push_back(L'"');
        for (wchar_t c : s) {
            if (c == L'"') r += L"\"\"";
            else if (c == L'\n' || c == L'\r') r.push_back(L' ');
            else r.push_back(c);
        }
        r.push_back(L'"');
        return r;
    }

    // 4) UTF-16 → UTF-8
    inline std::string W2U8(const std::wstring& w)
    {
        if (w.empty()) return {};
        int len = ::WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
        std::string s(len, '\0');
        ::WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), len, nullptr, nullptr);
        return s;
    }

    // 5) CSV 1行追記（BOM付きUTF-8, ヘッダ: ts,message）
    inline void AppendCsvLine(const std::wstring& msg)
    {
        static std::mutex            s_mtx;
        static std::wstring          s_openDate;     // "YYYYMMDD"

        std::lock_guard<std::mutex> lk(s_mtx);

        const std::wstring today = Today();
        const std::wstring ts = NowTs();

        // パス準備
        ::CreateDirectoryW(L"logs", nullptr); // 既にあってもOK
        wchar_t path[MAX_PATH]{};
        swprintf(path, MAX_PATH, L"logs\\%s_ui.csv", today.c_str());

        // 新規作成なら BOM + ヘッダ
        bool needHeader = false;
        {
            std::ifstream chk(path, std::ios::binary);
            needHeader = !chk.good();
        }
        std::ofstream ofs(path, std::ios::binary | std::ios::app);
        if (!ofs.is_open()) return;

        if (needHeader) {
            const unsigned char bom[3] = { 0xEF,0xBB,0xBF };
            ofs.write((const char*)bom, 3);
            const char* header = "ts,message\n";
            ofs.write(header, (std::streamsize)strlen(header));
        }

        // 行生成
        std::wstring row = CsvEscape(ts) + L"," + CsvEscape(msg) + L"\n";
        std::string  u8 = W2U8(row);
        ofs.write(u8.data(), (std::streamsize)u8.size());
        ofs.flush();
    }
} // namespace __seriallog_detail


// 受信・送信などの色は呼び出し側で自由に指定できる
// 例) RX: RGB(60,120,220), TX: RGB(0,150,0), など
// ★ UI出力と同じ文字列を CSV(logs\YYYYMMDD_ui.csv) にも出します。
inline void LogSerial(LPCTSTR tag, const CString& text, COLORREF rgb)
{
    // 表示用の組み立て
    CString line; line.Format(_T("[%s] %s"), tag, text.GetString());

    // 1) メインウィンドウへ投げる（色付き表示）
    if (CWnd* main = AfxGetMainWnd())
    {
        auto* payload = new CString(line); // 受け手で delete
        ::PostMessage(main->GetSafeHwnd(), WM_APP_APPEND_LOG,
            (WPARAM)rgb, (LPARAM)payload);
    }
    else
    {
        // 受け手不在ならデバッガへも出す
        CString dbg = line + _T("\r\n");
        ::OutputDebugString(dbg);
    }

    // 2) CSVへ同じ内容を追記（BOM付きUTF-8 / ts,message）
    __seriallog_detail::AppendCsvLine(std::wstring(line));
}

// オーバーロード（const wchar_t* なども気軽に渡せるように）
inline void LogSerial(LPCTSTR tag, LPCWSTR text, COLORREF rgb)
{
    LogSerial(tag, CString(text), rgb);
}
