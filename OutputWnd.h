// OutputWnd.h : interface of the COutputWnd class
//
#pragma once

#include <afxwin.h>
#include <afxdockablepane.h>
#include <afxtabctrl.h>
#include <afxcmn.h>
#include <afxrich.h>   // CRichEditCtrl

class COutputList : public CListBox
{
public:
    COutputList() {}
    virtual ~COutputList() {}

protected:
    afx_msg void OnContextMenu(CWnd*, CPoint);
    afx_msg void OnEditCopy();
    afx_msg void OnEditClear();
    afx_msg void OnViewOutput();
    DECLARE_MESSAGE_MAP()
};

class COutputWnd : public CDockablePane
{
public:
    COutputWnd() noexcept;
    virtual ~COutputWnd();

    void UpdateFonts();                   // 4 タブのフォントを更新
    void AddString(UINT tab, LPCTSTR s);  // 既存3タブ(Build/Debug/Find)に文字追記
    void SerialLog(LPCTSTR tag, LPCTSTR text, COLORREF color); // Serial タブに色付き追記
    void AppendLog(const CString& msg, COLORREF col);          // MainFrm からの汎用追記用

protected:
    // UI
    CMFCTabCtrl  m_wndTabs;
    COutputList  m_wndOutputBuild;
    COutputList  m_wndOutputDebug;
    COutputList  m_wndOutputFind;
    CRichEditCtrl m_wndSerial;

    CFont m_Font;

    void AdjustLayout();

protected:
    afx_msg int  OnCreate(LPCREATESTRUCT lpCreateStruct);
    afx_msg void OnSize(UINT nType, int cx, int cy);
    DECLARE_MESSAGE_MAP()
};
