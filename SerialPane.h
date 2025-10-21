//SerialPane.h
#pragma once
#include <afxwin.h>
#include <afxext.h>
#include <afxrich.h>
#include <string>

#include "SimpleSerialStub.h" // 疑似側のみ直接扱う

class CSerialPane : public CDockablePane {
    DECLARE_DYNAMIC(CSerialPane)
public:
    CSerialPane();
    virtual ~CSerialPane();

    void SetSimMode(bool on);
    bool IsSimMode() const { return m_simMode; }

    void AppendLog(const std::wstring& s);

protected:
    DECLARE_MESSAGE_MAP()
    afx_msg int  OnCreate(LPCREATESTRUCT lpCreateStruct);
    afx_msg void OnSize(UINT nType, int cx, int cy);
    virtual BOOL PreTranslateMessage(MSG* pMsg) override;
    afx_msg void OnDestroy();
    afx_msg void OnClickSend();
    afx_msg void OnClickSim();

    void OnSend();

private:
    // UI
    CRichEditCtrl m_output; // ログ
    CEdit         m_cmd;    // 入力
    CButton       m_btnSend;
    CButton       m_chkSim;

    // 疑似実体（実機は MainFrame::m_comm に委譲）
    SimpleSerialStub m_stub;
    bool             m_simMode = false;
};
