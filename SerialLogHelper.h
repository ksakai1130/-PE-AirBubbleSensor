// SerialLogHelper.h
#pragma once
#include <afxwin.h>   // AfxGetMainWnd, CString
#include <atlstr.h>

// アプリ内ロギング通知（MainFrm が拾えば色付き表示が可能）
#ifndef WM_APP_APPEND_LOG
#define WM_APP_APPEND_LOG (WM_APP + 210) // WP: COLORREF, LP: new CString*("[TAG] message")
#endif

// 受信・送信などの色は呼び出し側で自由に指定できる
// 例) RX: RGB(60,120,220), TX: RGB(0,150,0), STATUS: RGB(140,90,180) など
inline void LogSerial(LPCTSTR tag, const CString& text, COLORREF rgb)
{
    // ペイロード作成（MainFrm側で delete する）
    CString* payload = new CString;
    payload->Format(_T("[%s] %s"), tag, text.GetString());

    // メインウィンドウへ投げる（受け手がいなければデバッガに出して回収）
    if (CWnd* main = AfxGetMainWnd())
    {
        ::PostMessage(main->GetSafeHwnd(), WM_APP_APPEND_LOG,
            (WPARAM)rgb, (LPARAM)payload);
    }
    else
    {
        // Fallback: デバッガ出力（リーク回避）
        CString dbg = *payload + _T("\r\n");
        ::OutputDebugString(dbg);
        delete payload;
    }
}

// オーバーロード（const wchar_t* なども気軽に渡せるように）
inline void LogSerial(LPCTSTR tag, LPCWSTR text, COLORREF rgb)
{
    LogSerial(tag, CString(text), rgb);
}
