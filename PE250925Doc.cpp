// PE250925Doc.cpp : CPE250925Doc クラスの実装
#include "pch.h"
#include "framework.h"
#ifndef SHARED_HANDLERS
#include "PE250925.h"
#endif

#include "PE250925Doc.h"
#include "PE250925View.h"     // Viewクラス（DYNAMIC_CAST 用）
#include "MotionMessages.h"   // RunStatus / WM_APP_* 統一
#include <propkey.h>
#include <algorithm>
#include <string>
#include <vector>
#include "SerialLogHelper.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

IMPLEMENT_DYNCREATE(CPE250925Doc, CDocument)

BEGIN_MESSAGE_MAP(CPE250925Doc, CDocument)
END_MESSAGE_MAP()

CPE250925Doc::CPE250925Doc() noexcept {}
CPE250925Doc::~CPE250925Doc() {}

BOOL CPE250925Doc::OnNewDocument()
{
    if (!CDocument::OnNewDocument())
        return FALSE;

    SeedDummy();
    return TRUE;
}

void CPE250925Doc::Serialize(CArchive& ar)
{
    if (ar.IsStoring()) {
        // TODO: 保存
    }
    else {
        // TODO: 読込
    }
}

void CPE250925Doc::SeedDummy()
{
    m_pages.clear();

    const int firstPalette = 5120001; // 起点
    const int totalPages = 10;      // 10ページ
    const int worksPerPage = 5;       // 1ページ=5ワーク（表示は5列）

    for (int p = 0; p < totalPages; ++p) {
        PageViewData page;

        const int paletteCode = firstPalette + p * worksPerPage;
        page.paletteNo.Format(_T("%d"), paletteCode);

        for (int i = 0; i < worksPerPage; ++i) {
            WorkViewData w;
            const int productCode = paletteCode + i;
            w.productNo.Format(_T("%d"), productCode);

            bool ylNG = ((i % 3) == 1);
            bool ysNG = ((i % 4) == 2);
            w.ylJudge = ylNG ? Judge::NG : Judge::OK;
            w.ysJudge = ysNG ? Judge::NG : Judge::OK;

            if (w.ylJudge == Judge::NG) w.ylImagePath = _T("C:\\Users\\youtheng\\Desktop\\vs\\PE250925\\test.bmp");
            if (w.ysJudge == Judge::NG) w.ysImagePath = _T("C:\\Users\\youtheng\\Desktop\\vs\\PE250925\\test.bmp");

            page.works[i] = w;
        }
        m_pages.push_back(page);
    }

    UpdateAllViews(nullptr);
}

// ===== ここから 共通ステータス 連携 =====
void CPE250925Doc::SetRunStatus(RunStatus st)
{
    if (m_runStatus == st) return;
    m_runStatus = st;
    BroadcastStatusToViews(st, _T(""));
}

// ★★★ 受信1行の処理（ArduinoでもCtrl+Lでも共通）— ログ＋UI更新を一体化 ★★★
void CPE250925Doc::OnSerialLine(const std::string& line)
{
    CStringW wline(line.c_str()); wline.Trim();
    if (wline.IsEmpty()) return;

    // 受信ログ（青）
    LogSerial(_T("RX"), wline, RGB(60, 120, 220));

    // トークン分割
    std::vector<CString> tok;
    int start = 0;
    while (true) {
        int pos = wline.Find(L',', start);
        if (pos < 0) { tok.emplace_back(wline.Mid(start).Trim()); break; }
        tok.emplace_back(wline.Mid(start, pos - start).Trim());
        start = pos + 1;
    }
    auto eqi = [](const CString& a, const wchar_t* b) { return a.CompareNoCase(b) == 0; };
    auto has = [&](const wchar_t* s) { for (auto& t : tok) if (eqi(t, s)) return true; return false; };

    // 既定は Standby（共通型を使用）
    RunStatus st = RunStatus::Standby;

    if (!tok.empty()) {
        if (eqi(tok[0], L"EVENT")) {
            if (has(L"ESTOP"))                    st = RunStatus::EStop;
            else if (has(L"ERR"))                 st = RunStatus::Abnormal;
            else if (has(L"MODE") && has(L"RUN")) st = RunStatus::Running;
            else if (has(L"READY"))               st = RunStatus::Ready;
            else                                  st = RunStatus::Standby;
        }
        else if (eqi(tok[0], L"DONE")) {
            st = RunStatus::Done;
        }
        else if (eqi(tok[0], L"ERR")) {
            st = RunStatus::Abnormal;
        }
        else if (eqi(tok[0], L"STATUS")) {
            // STATUS,* はログに残すのみでもOK（必要ならここで要素を解析）
        }
        else {
            return; // 不明は無視
        }
    }

    // Doc の唯一状態に反映
    SetRunStatus(st);

    // UI反映のログ（薄紫）
    CString msg; msg.Format(_T("UI => 状態=%d"), (int)st);
    LogSerial(_T("STATUS"), msg, RGB(140, 90, 180));
}

void CPE250925Doc::BroadcastStatusToViews(RunStatus st, const CString& /*measuredAt*/)
{
    POSITION pos = GetFirstViewPosition();
    while (pos) {
        if (auto* v = DYNAMIC_DOWNCAST(CPE250925View, GetNextView(pos))) {
            v->PostMessage(WM_APP_UPDATE_STATUS_TIME, (WPARAM)st, 0);
        }
    }
}

#ifdef SHARED_HANDLERS
void CPE250925Doc::OnDrawThumbnail(CDC& dc, LPRECT lprcBounds)
{
    dc.FillSolidRect(lprcBounds, RGB(255, 255, 255));
    CString strText = _T("TODO: implement thumbnail drawing here");
    LOGFONT lf;
    CFont* pDefaultGUIFont = CFont::FromHandle((HFONT)GetStockObject(DEFAULT_GUI_FONT));
    pDefaultGUIFont->GetLogFont(&lf);
    lf.lfHeight = 36;
    CFont fontDraw; fontDraw.CreateFontIndirect(&lf);
    CFont* pOldFont = dc.SelectObject(&fontDraw);
    dc.DrawText(strText, lprcBounds, DT_CENTER | DT_WORDBREAK);
    dc.SelectObject(pOldFont);
}

void CPE250925Doc::InitializeSearchContent()
{
    CString strSearchContent; SetSearchContent(strSearchContent);
}

void CPE250925Doc::SetSearchContent(const CString& value)
{
    if (value.IsEmpty()) {
        RemoveChunk(PKEY_Search_Contents.fmtid, PKEY_Search_Contents.pid);
    }
    else {
        CMFCFilterChunkValueImpl* pChunk = nullptr;
        ATLTRY(pChunk = new CMFCFilterChunkValueImpl);
        if (pChunk != nullptr) {
            pChunk->SetTextValue(PKEY_Search_Contents, value, CHUNK_TEXT);
            SetChunkValue(pChunk);
        }
    }
}
#endif

#ifdef _DEBUG
void CPE250925Doc::AssertValid() const { CDocument::AssertValid(); }
void CPE250925Doc::Dump(CDumpContext& dc) const { CDocument::Dump(dc); }
#endif
