#pragma once

#include "PE250925Doc.h"
#include "MotionMessages.h"
#include "CDebugCaptureDlg.h"            // デバッグ撮影ダイアログ

// CPE250925View ビュー

class CPE250925View : public CView
{
protected:
    CPE250925View() noexcept;
    DECLARE_DYNCREATE(CPE250925View)

    // 属性
public:
    CPE250925Doc* GetDocument() const;

    // 描画
public:
    virtual void OnDraw(CDC* pDC);      // このビューを描画するためにオーバーライドされます。
    virtual BOOL PreCreateWindow(CREATESTRUCT& cs);
    virtual void OnInitialUpdate();

    // 印刷
public:
    virtual BOOL OnPreparePrinting(CPrintInfo* pInfo);
    virtual void OnBeginPrinting(CDC* pDC, CPrintInfo* pInfo);
    virtual void OnEndPrinting(CDC* pDC, CPrintInfo* pInfo);

    // 実装
public:
    virtual ~CPE250925View();
#ifdef _DEBUG
    virtual void AssertValid() const;
    virtual void Dump(CDumpContext& dc) const;
#endif

protected:
    DECLARE_MESSAGE_MAP()

    // ==== 画面表示用の状態 ====
protected:
    int       m_page{ 0 };              // 現在ページ
    RunStatus m_status = RunStatus::Standby;

    CImage m_imgPrev;                   // 「前へ」ボタン画像
    CImage m_imgNext;                   // 「次へ」ボタン画像
    CImage m_imgLogo;                   // 左上ロゴ画像

    CRect m_rcBtnPrev;                  // 「前へ」ボタンのヒット矩形
    CRect m_rcBtnNext;                  // 「次へ」ボタンのヒット矩形
    CRect m_rcLogo;                     // ロゴのヒット矩形

    // ==== 撮影エンジン & デバッグ画面 ====
protected:

    // 撮影セット番号（001,002,...）
    int m_nCaptureSetIndex{ 1 };

    // デバッグ撮影ダイアログ（modeless）
    CDebugCaptureDlg* m_pDebugDlg{ nullptr };

    // ロゴ長押し検出用フラグ
    bool       m_bLogoPressed{ false };
    ULONGLONG  m_ullLogoDownTick{ 0 };   // ★ GetTickCount64 用に 64bit に変更
    UINT_PTR   m_nLogoTimerId{ 0 };

    enum
    {
        LOGO_LONGPRESS_TIMER_ID = 1,     // タイマー ID
        LOGO_LONGPRESS_MS = 3000,        // 長押し判定時間[ms]
    };

    // デバッグ撮影画面を表示
    void ShowDebugDialog();

    // メッセージ ハンドラ
protected:
    // コンテキストメニュー/印刷関係
    afx_msg void OnFilePrintPreview();
    afx_msg void OnRButtonUp(UINT nFlags, CPoint point);
    afx_msg void OnContextMenu(CWnd* pWnd, CPoint point);

    // ページ切り替え
    afx_msg void OnViewPrev();
    afx_msg void OnViewNext();
    afx_msg void OnUpdateViewPrev(CCmdUI* pCmdUI);
    afx_msg void OnUpdateViewNext(CCmdUI* pCmdUI);

    // マウス・タイマー
    afx_msg void OnLButtonUp(UINT nFlags, CPoint point);
    afx_msg void OnLButtonDown(UINT nFlags, CPoint point);
    afx_msg void OnTimer(UINT_PTR nIDEvent);
    afx_msg void OnDestroy();

    // ★ 背景消去（フリッカ対策）
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);

    // Doc→View 状態/時刻更新
    afx_msg LRESULT OnUpdateStatusTime(WPARAM wParam, LPARAM lParam);
};

#ifndef _DEBUG  // PE250925View.cpp のデバッグ バージョン
inline CPE250925Doc* CPE250925View::GetDocument() const
{
    return reinterpret_cast<CPE250925Doc*>(m_pDocument);
}
#endif
