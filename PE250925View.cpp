// PE250925View.cpp : CPE250925View クラスの実装
#include "pch.h"
#include "framework.h"
#ifndef SHARED_HANDLERS
#include "PE250925.h"
#endif

#include "PE250925Doc.h"
#include "PE250925View.h"
#include "MotionMessages.h"
#include "CDebugCaptureDlg.h"   // ★ デバッグ撮影ダイアログ
#include <atlimage.h>
#include <algorithm>

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

// === ヘルパ ===
static void DrawRoundedRect(CDC& dc, const CRect& r, COLORREF fill, COLORREF border = RGB(180, 180, 180))
{
    CBrush br(fill); CPen pen(PS_SOLID, 1, border);
    CBrush* ob = dc.SelectObject(&br); CPen* op = dc.SelectObject(&pen);
    dc.RoundRect(r, CPoint(8, 8));
    dc.SelectObject(op); dc.SelectObject(ob);
}
static void DrawRoundedRectBorder(CDC& dc, const CRect& r, COLORREF border = RGB(180, 180, 180))
{
    CPen pen(PS_SOLID, 1, border);
    CPen* op = dc.SelectObject(&pen);
    HBRUSH hOldBr = (HBRUSH)dc.SelectObject(GetStockObject(HOLLOW_BRUSH));
    dc.RoundRect(r, CPoint(8, 8));
    dc.SelectObject(hOldBr);
    dc.SelectObject(op);
}
static BOOL FileExists(LPCTSTR path)
{
    DWORD attr = GetFileAttributes(path);
    return (attr != INVALID_FILE_ATTRIBUTES) && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}
static void DrawImageFit(CDC& dc, const CString& path, const CRect& box)
{
    if (path.IsEmpty() || !FileExists(path)) return;
    CImage img; if (FAILED(img.Load(path))) return;
    const int iw = img.GetWidth(), ih = img.GetHeight(); if (iw <= 0 || ih <= 0) return;
    const double s = std::min((double)box.Width() / iw, (double)box.Height() / ih);
    const int w = (int)(iw * s), h = (int)(ih * s);
    const int x = box.left + (box.Width() - w) / 2;
    const int y = box.top + (box.Height() - h) / 2;
    int old = SetStretchBltMode(dc.m_hDC, HALFTONE);
    img.Draw(dc.m_hDC, x, y, w, h);
    SetStretchBltMode(dc.m_hDC, old);
}

// （※今は使っていないが残しておく旧バッジ描画）
static void DrawBadge(CDC& dc, const CRect& r, bool isOK)
{
    COLORREF c = isOK ? RGB(125, 181, 125) : RGB(220, 30, 30);
    DrawRoundedRect(dc, r, c, c);
    int oldBk = dc.SetBkMode(TRANSPARENT);
    COLORREF old = dc.SetTextColor(RGB(255, 255, 255));
    dc.DrawText(isOK ? _T("OK") : _T("NG"), (LPRECT)&r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    dc.SetTextColor(old); dc.SetBkMode(oldBk);
}

// ★ Judge に応じて "-", OK, NG を描く
static void DrawJudgeBadge(CDC& dc, const CRect& r, Judge j)
{
    CString text;
    COLORREF fill;

    switch (j)
    {
    case Judge::OK:
        text = _T("OK");
        fill = RGB(125, 181, 125);      // 緑
        break;
    case Judge::NG:
        text = _T("NG");
        fill = RGB(220, 30, 30);        // 赤
        break;
    case Judge::Unknown:
    default:
        text = _T("-");
        fill = RGB(180, 180, 180);      // グレー
        break;
    }

    DrawRoundedRect(dc, r, fill, fill);

    int oldBk = dc.SetBkMode(TRANSPARENT);
    COLORREF old = dc.SetTextColor(RGB(255, 255, 255));
    dc.DrawText(text, (LPRECT)&r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    dc.SetTextColor(old);
    dc.SetBkMode(oldBk);
}

static void DrawStatusPill(CDC& dc, const CRect& r, const CString& text,
    COLORREF fill, COLORREF border, COLORREF txt = RGB(0, 0, 0))
{
    DrawRoundedRect(dc, r, fill, border);
    int oldBk = dc.SetBkMode(TRANSPARENT);
    COLORREF old = dc.SetTextColor(txt);
    CRect t = r; t.DeflateRect(10, 0);
    dc.DrawText(text, t, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    dc.SetTextColor(old); dc.SetBkMode(oldBk);
}

static void GetStatusStyle(RunStatus st, CString& label,
    COLORREF& fill, COLORREF& border, COLORREF& txt)
{
    switch (st) {
    case RunStatus::Standby:
        label = _T("待機");
        fill = RGB(230, 230, 230);
        border = RGB(180, 180, 180);
        txt = RGB(20, 20, 20);
        break;
    case RunStatus::Ready:
        label = _T("準備完了");
        fill = RGB(200, 230, 255);
        border = RGB(60, 130, 200);
        txt = RGB(20, 50, 90);
        break;
    case RunStatus::Running:
        label = _T("運転中");
        fill = RGB(190, 235, 190);
        border = RGB(60, 160, 60);
        txt = RGB(15, 60, 15);
        break;
    case RunStatus::Complete:
        label = _T("検査終了");
        fill = RGB(200, 245, 240);
        border = RGB(50, 160, 150);
        txt = RGB(10, 80, 80);
        break;
    case RunStatus::Abnormal:
        label = _T("異常");
        fill = RGB(255, 220, 180);
        border = RGB(220, 140, 60);
        txt = RGB(90, 40, 0);
        break;
    case RunStatus::EStop:
        label = _T("非常停止");
        fill = RGB(255, 190, 190);
        border = RGB(220, 60, 60);
        txt = RGB(90, 10, 10);
        break;
    }
}



// ===================== CPE250925View =====================
IMPLEMENT_DYNCREATE(CPE250925View, CView)

BEGIN_MESSAGE_MAP(CPE250925View, CView)
    ON_COMMAND(ID_FILE_PRINT, &CView::OnFilePrint)
    ON_COMMAND(ID_FILE_PRINT_DIRECT, &CView::OnFilePrint)
    ON_COMMAND(ID_FILE_PRINT_PREVIEW, &CPE250925View::OnFilePrintPreview)
    ON_WM_CONTEXTMENU()
    ON_WM_RBUTTONUP()

    ON_COMMAND(ID_VIEW_PREV, &CPE250925View::OnViewPrev)
    ON_COMMAND(ID_VIEW_NEXT, &CPE250925View::OnViewNext)
    ON_UPDATE_COMMAND_UI(ID_VIEW_PREV, &CPE250925View::OnUpdateViewPrev)
    ON_UPDATE_COMMAND_UI(ID_VIEW_NEXT, &CPE250925View::OnUpdateViewNext)

    ON_MESSAGE(WM_APP_UPDATE_STATUS_TIME, &CPE250925View::OnUpdateStatusTime)

    ON_WM_LBUTTONDOWN()
    ON_WM_LBUTTONUP()
    ON_WM_TIMER()
    ON_WM_DESTROY()
    ON_WM_ERASEBKGND()
END_MESSAGE_MAP()

CPE250925View::CPE250925View() noexcept {}
CPE250925View::~CPE250925View() {}

BOOL CPE250925View::PreCreateWindow(CREATESTRUCT& cs)
{
    return CView::PreCreateWindow(cs);
}

void CPE250925View::OnInitialUpdate()
{
    CView::OnInitialUpdate();

    if (m_imgPrev.IsNull()) m_imgPrev.Load(_T("C:\\Users\\youtheng\\Desktop\\vs\\PE250925\\Material\\prev.png"));
    if (m_imgNext.IsNull()) m_imgNext.Load(_T("C:\\Users\\youtheng\\Desktop\\vs\\PE250925\\Material\\next.png"));
    if (m_imgLogo.IsNull()) m_imgLogo.Load(_T("C:\\Users\\youtheng\\Desktop\\vs\\PE250925\\Material\\YE_logoOnly(W).png"));

    // ★ ここにあった m_engine.Initialize() / m_nCaptureSetIndex 初期化は削除
}

void CPE250925View::OnDraw(CDC* pDC)
{
    CPE250925Doc* pDoc = GetDocument();
    ASSERT_VALID(pDoc);
    if (!pDoc) return;

    // Doc の唯一状態を反映
    m_status = pDoc->m_runStatus;

    const int pageCount = (int)pDoc->m_pages.size();
    if (pageCount == 0) return;
    if (m_page >= pageCount) m_page = pageCount - 1;
    const PageViewData& page = pDoc->m_pages[m_page];

    CRect rc; GetClientRect(&rc);

    CDC mem; mem.CreateCompatibleDC(pDC);
    CBitmap bmp; bmp.CreateCompatibleBitmap(pDC, rc.Width(), rc.Height());
    CBitmap* oldBmp = mem.SelectObject(&bmp);
    mem.FillSolidRect(rc, RGB(245, 245, 245));

    LOGFONT lf{}; _tcscpy_s(lf.lfFaceName, _T("Meiryo UI"));
    lf.lfHeight = -MulDiv(18, GetDeviceCaps(pDC->m_hDC, LOGPIXELSY), 72);
    CFont fHeader; fHeader.CreateFontIndirect(&lf);
    lf.lfHeight = -MulDiv(12, GetDeviceCaps(pDC->m_hDC, LOGPIXELSY), 72);
    CFont fText;   fText.CreateFontIndirect(&lf);

    const int margin = 12, headerH = 72;
    CRect rcOuter = rc; rcOuter.DeflateRect(margin, margin);
    CRect rcHeader = rcOuter; rcHeader.bottom = rcHeader.top + headerH;
    CRect rcBody = rcOuter; rcBody.top = rcHeader.bottom + 4;

    // Header 背景＋下線
    mem.FillSolidRect(rcHeader, RGB(255, 255, 255));
    CPen pen(PS_SOLID, 1, RGB(200, 200, 200)); CPen* op = mem.SelectObject(&pen);
    mem.MoveTo(rcHeader.left, rcHeader.bottom - 1); mem.LineTo(rcHeader.right, rcHeader.bottom - 1);
    mem.SelectObject(op);

    // 左：ロゴ
    int logoW = 0, logoH = 0;
    const int logoPad = 8;
    m_rcLogo.SetRectEmpty();
    if (!m_imgLogo.IsNull()) {
        const int iw = m_imgLogo.GetWidth(), ih = m_imgLogo.GetHeight();
        if (iw > 0 && ih > 0) {
            const int maxH = (rcHeader.Height() - logoPad * 2);
            const double s = std::min(1.0, (double)maxH / ih);
            logoW = (int)(iw * s); logoH = (int)(ih * s);
            const int x = rcHeader.left + logoPad;
            const int y = rcHeader.top + (rcHeader.Height() - logoH) / 2;
            int old = SetStretchBltMode(mem.m_hDC, HALFTONE);
            POINT oldOrg{}; SetBrushOrgEx(mem.m_hDC, 0, 0, &oldOrg);
            m_imgLogo.Draw(mem.m_hDC, x, y, logoW, logoH);
            SetBrushOrgEx(mem.m_hDC, oldOrg.x, oldOrg.y, nullptr);
            SetStretchBltMode(mem.m_hDC, old);

            // ロゴのヒット矩形を保存（長押し判定用）
            m_rcLogo.SetRect(x, y, x + logoW, y + logoH);
        }
    }

    // ステータスピル（縦位置を中央に）
    const int pillH = 32;
    CRect rcPill = rcHeader;
    rcPill.left += (logoW > 0 ? (logoW + logoPad * 2) : logoPad);
    rcPill.top = rcHeader.top + (rcHeader.Height() - pillH) / 2;
    rcPill.bottom = rcPill.top + pillH;
    rcPill.right = rcPill.left + 160;

    CString stLabel; COLORREF stFill{}, stBorder{}, stTxt{};
    GetStatusStyle(m_status, stLabel, stFill, stBorder, stTxt);
    CFont* ofH = mem.SelectObject(&fHeader);
    DrawStatusPill(mem, rcPill, stLabel, stFill, stBorder, stTxt);
    mem.SelectObject(ofH);

    // パレット番号（ステータスピルと完全に縦位置合わせ）
    CFont* of = mem.SelectObject(&fHeader);
    CRect rcPal;
    rcPal.left = rcPill.right + 12;
    rcPal.top = rcPill.top;
    rcPal.bottom = rcPill.bottom;
    rcPal.right = rcPal.left + 360;
    int oldBk = mem.SetBkMode(TRANSPARENT);
    mem.DrawText(CString(_T("パレット番号:")) + page.paletteNo, rcPal, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    mem.SetBkMode(oldBk);
    mem.SelectObject(of);

    // 右：Prev画像  n/N  Next画像
    CRect rcRight = rcHeader; rcRight.left = rcRight.right - 260;
    const int btn = 40, pad = 16;
    int cy = rcHeader.top + (rcHeader.Height() - btn) / 2;
    CRect rcBtnNext(rcRight.right - pad - btn, cy, rcRight.right - pad, cy + btn);
    CRect rcBtnPrev = rcBtnNext; rcBtnPrev.OffsetRect(-(btn + 100), 0);
    CRect rcPage(rcBtnPrev.right + 8, cy, rcBtnNext.left - 8, cy + btn);

    auto DrawButtonImageFit = [&](CImage& img, const CRect& box)
        {
            if (img.IsNull()) return;
            const int iw = img.GetWidth(), ih = img.GetHeight(); if (iw <= 0 || ih <= 0) return;
            const double s = std::min((double)box.Width() / iw, (double)box.Height() / ih);
            const int w = (int)(iw * s), h = (int)(ih * s);
            const int x = box.left + (box.Width() - w) / 2;
            const int y = box.top + (box.Height() - h) / 2;
            int old = SetStretchBltMode(mem.m_hDC, HALFTONE);
            img.Draw(mem.m_hDC, x, y, w, h);
            SetStretchBltMode(mem.m_hDC, old);
        };
    DrawButtonImageFit(m_imgPrev, rcBtnPrev);
    DrawButtonImageFit(m_imgNext, rcBtnNext);

    CString pageTxt; pageTxt.Format(_T("%d/%d"), m_page + 1, pageCount);
    CFont* of2 = mem.SelectObject(&fHeader);
    int oldBk2 = mem.SetBkMode(TRANSPARENT);
    mem.DrawText(pageTxt, rcPage, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    mem.SetBkMode(oldBk2);
    mem.SelectObject(of2);

    m_rcBtnPrev = rcBtnPrev;
    m_rcBtnNext = rcBtnNext;

    // 本体（5列×1行）
    mem.SelectObject(&fText);
    const int cols = 5, rows = 1;
    const int colW = rcBody.Width() / cols;
    const int rowH = rcBody.Height() / rows; (void)rowH;

    for (int c = 0; c < cols; ++c) {
        const WorkViewData& w = page.works[c];
        CRect cell(rcBody.left + c * colW, rcBody.top,
            rcBody.left + (c + 1) * colW - 2, rcBody.bottom - 2);

        // ★★ ワーク全体の判定（Unknown / OK / NG） ★★
        Judge overall = w.judge();
        const bool isUnknown = (overall == Judge::Unknown);
        const bool isOK = (overall == Judge::OK);

        // 背景色：未検査は中立グレー、それ以外は OK/NG で色分け
        COLORREF bg;
        if (isUnknown)
        {
            bg = RGB(235, 235, 235);              // 未検査：薄いグレー
        }
        else
        {
            bg = isOK ? RGB(210, 235, 210)        // OK：薄い緑
                : RGB(255, 205, 205);       // NG：薄い赤
        }
        DrawRoundedRect(mem, cell, bg);

        // 製品番号帯
        CRect rProd = cell; rProd.bottom = rProd.top + 24; rProd.DeflateRect(6, 4);
        mem.DrawText(w.productNo, rProd, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        // 判定バッジ（overall に応じて "-", OK, NG）
        CRect rBadge = rProd;
        rBadge.top = rProd.bottom + 4;
        rBadge.bottom = rBadge.top + 26;
        rBadge.DeflateRect(8, 0);
        DrawJudgeBadge(mem, rBadge, overall);

        // YL/YS 画像枠
        const int labelH = 18;
        const int gap = 10;
        const int innerLeft = cell.left + 6;
        const int innerRight = cell.right - 6;

        // YL
        CRect rYL(innerLeft, rBadge.bottom + 8, innerRight, rBadge.bottom + 8 + labelH);
        int oldBk3 = mem.SetBkMode(TRANSPARENT);
        mem.DrawText(_T("YL"), rYL, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        mem.SetBkMode(oldBk3);

        int remainTop = rYL.bottom + 4;
        int remainBottom = cell.bottom - 8;
        int remainH = remainBottom - remainTop;

        CRect boxYL(innerLeft, remainTop, innerRight, remainTop + (remainH / 2 - labelH / 2));
        DrawRoundedRectBorder(mem, boxYL);
        if (w.ylJudge == Judge::NG && !w.ylImagePath.IsEmpty()) DrawImageFit(mem, w.ylImagePath, boxYL);

        // YS
        CRect rYS(innerLeft, boxYL.bottom + gap, innerRight, boxYL.bottom + gap + labelH);
        int oldBk4 = mem.SetBkMode(TRANSPARENT);
        mem.DrawText(_T("YS"), CRect(rYS.left + 6, rYS.top, rYS.right, rYS.bottom),
            DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        mem.SetBkMode(oldBk4);

        CRect boxYS(innerLeft, rYS.bottom + 4, innerRight, remainBottom);
        DrawRoundedRectBorder(mem, boxYS);
        if (w.ysJudge == Judge::NG && !w.ysImagePath.IsEmpty()) DrawImageFit(mem, w.ysImagePath, boxYS);
    }

    pDC->BitBlt(0, 0, rc.Width(), rc.Height(), &mem, 0, 0, SRCCOPY);
    mem.SelectObject(oldBmp);
}

// 印刷
void CPE250925View::OnFilePrintPreview()
{
#ifndef SHARED_HANDLERS
    AFXPrintPreview(this);
#endif
}

BOOL CPE250925View::OnPreparePrinting(CPrintInfo* pInfo)
{
    return DoPreparePrinting(pInfo);
}

void CPE250925View::OnBeginPrinting(CDC* /*pDC*/, CPrintInfo* /*pInfo*/) {}
void CPE250925View::OnEndPrinting(CDC* /*pDC*/, CPrintInfo* /*pInfo*/) {}

void CPE250925View::OnRButtonUp(UINT /* nFlags */, CPoint point)
{
    ClientToScreen(&point);
    OnContextMenu(this, point);
}

void CPE250925View::OnContextMenu(CWnd* /* pWnd */, CPoint point)
{
#ifndef SHARED_HANDLERS
    theApp.GetContextMenuManager()->ShowPopupMenu(IDR_POPUP_EDIT, point.x, point.y, this, TRUE);
#endif
}


// ===== 診断 =====
#ifdef _DEBUG
void CPE250925View::AssertValid() const { CView::AssertValid(); }
void CPE250925View::Dump(CDumpContext& dc) const { CView::Dump(dc); }

CPE250925Doc* CPE250925View::GetDocument() const
{
    ASSERT(m_pDocument->IsKindOf(RUNTIME_CLASS(CPE250925Doc)));
    return (CPE250925Doc*)m_pDocument;
}
#endif //_DEBUG


// ===== ページめくり =====
void CPE250925View::OnViewPrev()
{
    if (m_page > 0) { --m_page; Invalidate(); }
}

void CPE250925View::OnViewNext()
{
    int pageCount = (int)GetDocument()->m_pages.size();
    if (m_page + 1 < pageCount) { ++m_page; Invalidate(); }
}

// ツールバー/メニューの有効・無効制御
void CPE250925View::OnUpdateViewPrev(CCmdUI* pCmdUI)
{
    // 先頭ページでは「前へ」を無効化
    pCmdUI->Enable(m_page > 0);
}

void CPE250925View::OnUpdateViewNext(CCmdUI* pCmdUI)
{
    // 最終ページでは「次へ」を無効化
    int pageCount = (int)GetDocument()->m_pages.size();
    pCmdUI->Enable(m_page + 1 < pageCount);
}


// 左クリック（長押し開始判定用）
void CPE250925View::OnLButtonDown(UINT nFlags, CPoint pt)
{
    CView::OnLButtonDown(nFlags, pt);

    // ロゴ上で押されたら長押し判定スタート
    if (m_rcLogo.PtInRect(pt))
    {
        m_bLogoPressed = true;
        m_ullLogoDownTick = GetTickCount64();  // ★ ここを64bit版に

        if (m_nLogoTimerId == 0)
        {
            m_nLogoTimerId = SetTimer(LOGO_LONGPRESS_TIMER_ID, 100, nullptr);
        }
    }
}

// マウスクリックでページ送り（右上の画像ボタンをヒット）＋長押し解除
void CPE250925View::OnLButtonUp(UINT nFlags, CPoint pt)
{
    // 長押しキャンセル
    m_bLogoPressed = false;
    if (m_nLogoTimerId != 0)
    {
        KillTimer(m_nLogoTimerId);
        m_nLogoTimerId = 0;
    }

    // ページ送りボタン
    if (m_rcBtnPrev.PtInRect(pt)) { OnViewPrev(); return; }
    if (m_rcBtnNext.PtInRect(pt)) { OnViewNext(); return; }

    CView::OnLButtonUp(nFlags, pt);
}

// タイマー（ロゴ長押しチェック）
void CPE250925View::OnTimer(UINT_PTR nIDEvent)
{
    if (nIDEvent == LOGO_LONGPRESS_TIMER_ID)
    {
        if (m_bLogoPressed)
        {
            ULONGLONG now = GetTickCount64();            // ★ 64bit
            ULONGLONG diff = now - m_ullLogoDownTick;     // ★ 64bit

            if (diff >= LOGO_LONGPRESS_MS)
            {
                // 3秒以上押されていた → デバッグ画面を表示
                m_bLogoPressed = false;

                if (m_nLogoTimerId != 0)
                {
                    KillTimer(m_nLogoTimerId);
                    m_nLogoTimerId = 0;
                }

                ShowDebugDialog();
            }
        }
        else
        {
            if (m_nLogoTimerId != 0)
            {
                KillTimer(m_nLogoTimerId);
                m_nLogoTimerId = 0;
            }
        }
    }

    CView::OnTimer(nIDEvent);
}

// View破棄時の後片付け
void CPE250925View::OnDestroy()
{
    // デバッグダイアログを閉じる
    if (m_pDebugDlg && ::IsWindow(m_pDebugDlg->GetSafeHwnd()))
    {
        m_pDebugDlg->DestroyWindow();
    }
    delete m_pDebugDlg;
    m_pDebugDlg = nullptr;

    // ★ ここにあった m_engine.Finalize() は削除

    CView::OnDestroy();
}

BOOL CPE250925View::OnEraseBkgnd(CDC* pDC)
{
    // 何もしないことで、背景の白塗りを抑止
    // → 自前のダブルバッファ描画だけが走るのでフリッカ軽減
    return TRUE;
}

// デバッグ撮影ダイアログ表示
void CPE250925View::ShowDebugDialog()
{
    // すでに開いている場合は前面に出すだけ
    if (m_pDebugDlg && ::IsWindow(m_pDebugDlg->GetSafeHwnd()))
    {
        m_pDebugDlg->ShowWindow(SW_SHOWNORMAL);
        m_pDebugDlg->SetForegroundWindow();
        return;
    }

    // 新しく modeless で作成（★ CPhotometricEngine は渡さない）
    m_pDebugDlg = new CDebugCaptureDlg(this);
    if (!m_pDebugDlg->Create(IDD_DEBUG_CAPTURE, this))
    {
        AfxMessageBox(_T("デバッグキャプチャ画面の作成に失敗しました。"));
        delete m_pDebugDlg;
        m_pDebugDlg = nullptr;
        return;
    }

    m_pDebugDlg->ShowWindow(SW_SHOWNORMAL);
}

// Doc→View 状態/時刻（時刻は無視）更新
LRESULT CPE250925View::OnUpdateStatusTime(WPARAM wParam, LPARAM lParam)
{
    // 状態のみ反映
    m_status = static_cast<RunStatus>(wParam);

    // 時刻は使わないので、来ていても解放のみ
    CString* pTime = reinterpret_cast<CString*>(lParam);
    if (pTime) delete pTime;

    Invalidate(FALSE);
    return 0;
}
