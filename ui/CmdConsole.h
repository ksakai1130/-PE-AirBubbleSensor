//CmdConsole.h

#pragma once
#include <afxwin.h>
#include <vector>
#include <functional> 

class CmdConsole {
public:
    bool create(CWnd* parent, UINT idEdit = 0xF100);
    void show(BOOL on);
    BOOL visible() const { return m_visible; }
    void onKey(MSG* pMsg, std::function<void(const CString&)> submit, std::function<void()> onEsc);

    // ユーティリティ
    static std::vector<CString> SplitCSV(const CString& s);

    CEdit& edit() { return m_edit; }

private:
    CEdit m_edit;
    BOOL m_visible{ FALSE };
    CWnd* m_parent{ nullptr };
};
