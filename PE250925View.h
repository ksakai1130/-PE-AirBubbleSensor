// PE250925View.h : CPE250925View クラスのインターフェイス
#pragma once

class CPE250925Doc;

#include <atlimage.h>

// Doc→View 通知メッセージ（未定義なら定義）
#ifndef WM_APP_UPDATE_STATUS_TIME
#define WM_APP_UPDATE_STATUS_TIME (WM_APP + 100)
#endif

class CPE250925View : public CView
{
protected:
    CPE250925View() noexcept;
    DECLARE_DYNCREATE(CPE250925View)

public:
    CPE250925Doc* GetDocument() const;

    // ==== RunStatus は public に ====
    enum class RunStatus {
        Standby,   // 待機
        Ready,     // 準備完了
        Running,   // 運転中
        Done,      // 検査終了
        Abnormal,  // 異常
        EStop      // 非常停止
    };
    RunStatus m_status = RunStatus::Standby;

public:
    // 描画・初期化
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

#ifdef _DEBUG
    virtual void AssertValid() const override;
    virtual void Dump(CDumpContext& dc) const override;
#endif

protected:
    // ===== ページング/ボタン関係 =====
    int   m_page = 0;
    CRect m_rcBtnPrev;
    CRect m_rcBtnNext;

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

    // Doc からの状態通知
    //  wParam: RunStatus, lParam: CString*（来ていれば delete）
    afx_msg LRESULT OnUpdateStatusTime(WPARAM wParam, LPARAM lParam);

    // 右クリックメニュー（← 重複しないように1回だけ宣言）
    afx_msg void OnRButtonUp(UINT nFlags, CPoint point);
    afx_msg void OnContextMenu(CWnd* pWnd, CPoint point);

    // 印刷プレビュー
    afx_msg void OnFilePrintPreview();

    DECLARE_MESSAGE_MAP()
};

#ifndef _DEBUG  // PE250925View.cpp のデバッグ バージョン
inline CPE250925Doc* CPE250925View::GetDocument() const
{
    return reinterpret_cast<CPE250925Doc*>(m_pDocument);
}
#endif
