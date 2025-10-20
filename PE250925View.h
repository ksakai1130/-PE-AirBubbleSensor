// PE250925View.h : CPE250925View クラスのインターフェイス
#pragma once

class CPE250925Doc;

#include <atlimage.h>
#include "MotionMessages.h"  // ★ RunStatus / WM_APP_* 共通

class CPE250925View : public CView
{
protected:
    CPE250925View() noexcept;
    DECLARE_DYNCREATE(CPE250925View)

public:
    CPE250925Doc* GetDocument() const;

    // 描画・ウィンドウ作成
    virtual void OnDraw(CDC* pDC) override;
    virtual BOOL PreCreateWindow(CREATESTRUCT& cs) override;
    virtual void OnInitialUpdate() override;

protected:
    // 印刷
    virtual BOOL OnPreparePrinting(CPrintInfo* pInfo) override;
    virtual void OnBeginPrinting(CDC* pDC, CPrintInfo* pInfo) override;
    virtual void OnEndPrinting(CDC* pDC, CPrintInfo* pInfo) override;

public:
    virtual ~CPE250925View();

    // 現在の運転状態（共通列挙を使用）
    RunStatus m_status = RunStatus::Standby;

#ifdef _DEBUG
    virtual void AssertValid() const override;
    virtual void Dump(CDumpContext& dc) const override;
#endif

protected:
    // ページング/ボタン関係
    int   m_page = 0;         // 現在ページ（0始まり）
    CRect m_rcBtnPrev;        // 右上Prevボタンのヒット領域
    CRect m_rcBtnNext;        // 右上Nextボタンのヒット領域

    // 画像ボタン
    CImage m_imgPrev;
    CImage m_imgNext;
    CImage m_imgLogo;

    // クリック検出
    afx_msg void OnLButtonUp(UINT nFlags, CPoint point);

    // ページめくり
    afx_msg void OnViewPrev();
    afx_msg void OnViewNext();
    afx_msg void OnUpdateViewPrev(CCmdUI* pCmdUI);
    afx_msg void OnUpdateViewNext(CCmdUI* pCmdUI);

    // Doc/受信スレッドからの状態更新（WM_APP_UPDATE_STATUS_TIME）
    //  wParam: RunStatus（enum値）
    //  lParam: CString*（旧互換。使わないので delete のみ）
    afx_msg LRESULT OnUpdateStatusTime(WPARAM wParam, LPARAM lParam);

protected:
    afx_msg void OnFilePrintPreview();
    afx_msg void OnRButtonUp(UINT nFlags, CPoint point);
    afx_msg void OnContextMenu(CWnd* pWnd, CPoint point);
    DECLARE_MESSAGE_MAP()
};

#ifndef _DEBUG  // PE250925View.cpp のデバッグ バージョン
inline CPE250925Doc* CPE250925View::GetDocument() const
{
    return reinterpret_cast<CPE250925Doc*>(m_pDocument);
}
#endif
