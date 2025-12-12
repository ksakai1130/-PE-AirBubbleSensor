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
#include "notify/AudioNotifier.h"

static AudioNotifier g_audio; // ← この定義がないと E0020 が出る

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

    const int firstPalette = 5120001;  // 起点
    const int totalPages = 10;       // 10ページ
    const int worksPerPage = 5;        // 1ページ=5ワーク（表示は5列）

    for (int p = 0; p < totalPages; ++p)
    {
        PageViewData page;

        const int paletteCode = firstPalette + p * worksPerPage;
        page.paletteNo.Format(_T("%d"), paletteCode);

        for (int i = 0; i < worksPerPage; ++i)
        {
            WorkViewData w;
            const int productCode = paletteCode + i;
            w.productNo.Format(_T("%d"), productCode);

            // ★初期状態：画像パス空＆「未検査」
            w.ylJudge = Judge::Unknown;
            w.ysJudge = Judge::Unknown;
            w.ylImagePath.Empty();
            w.ysImagePath.Empty();

            page.works[i] = w;
        }


        m_pages.push_back(page);
    }

    UpdateAllViews(nullptr);
}

// ★撮影で得られた Albedo パスを Doc に反映するヘルパ
//  globalIndex: 0,1,2,... の通し番号（例: setIndex-1 をそのまま入れる）
//  ylPath / ysPath が空文字なら、その側は変更しない
void CPE250925Doc::SetWorkResultByIndex(
    int globalIndex,
    const CString& ylPath,
    const CString& ysPath)
{
    const int worksPerPage = 5;

    if (globalIndex < 0) return;

    int pageIndex = globalIndex / worksPerPage;
    int workIndex = globalIndex % worksPerPage;

    if (pageIndex < 0 || pageIndex >= (int)m_pages.size()) return;
    if (workIndex < 0 || workIndex >= worksPerPage) return;

    WorkViewData& w = m_pages[pageIndex].works[workIndex];

    // 今回は「全部NGとしていい」とのことなので、画像を入れた側はNGにしておく
    if (!ylPath.IsEmpty())
    {
        w.ylImagePath = ylPath;
        w.ylJudge = Judge::NG;
    }
    if (!ysPath.IsEmpty())
    {
        w.ysImagePath = ysPath;
        w.ysJudge = Judge::NG;
    }

    UpdateAllViews(nullptr);
}

// ===== ここから 共通ステータス 連携 =====
void CPE250925Doc::SetRunStatus(RunStatus st)
{
    // 同じ状態なら何もしない（＝音も鳴らさない）
    if (m_runStatus == st) return;

    m_runStatus = st;

    // ★ 状態変化に応じて音声再生
    //   STOP は無音、という仕様なので Standby / Ready は鳴らさない
    switch (st)
    {
    case RunStatus::Running:
        g_audio.play(AudioEvent::RunStart);   // 「運転を開始します！.wav」
        break;

    case RunStatus::EStop:
        g_audio.play(AudioEvent::Estop);      // 「緊急停止します.wav」
        break;

    case RunStatus::Abnormal:
        g_audio.play(AudioEvent::Error);      // 「異常が発生しました！.wav」
        break;

    case RunStatus::Complete:
        g_audio.play(AudioEvent::Complete);   // 「検査が終了しました.wav」
        break;

    default:
        // Standby / Ready などは無音
        break;
    }

    // 画面側へステータス配信
    BroadcastStatusToViews(st, _T(""));
}


// ★★★ 受信1行の処理（ArduinoでもCtrl+Lでも共通）— ログ＋最小限の状態反映 ★★★
// NO-STATUSプロトコル：OK/ERR,<code>/EVENT,ESTOP/EVENT,HOME/EVENT,STARTのみ有効
void CPE250925Doc::OnSerialLine(const std::string& line)
{
    CStringW wline(line.c_str()); wline.Trim();
    if (wline.IsEmpty()) return;

    // 1) 受信ログ（青）
    LogSerial(_T("RX"), wline, RGB(60, 120, 220));

    // UI,～ で来たらプレフィクスを剥がす（UI通知と互換）
    if (wline.Left(3).CompareNoCase(L"UI,") == 0) {
        wline = wline.Mid(3);
    }

    // 2) 致命系だけ即時反映（既存）
    if (wline.Left(11).CompareNoCase(L"EVENT,ESTOP") == 0) {
        SetRunStatus(RunStatus::EStop);
        LogSerial(_T("STATUS"), L"UI => 状態=EStop", RGB(140, 90, 180));
        return;
    }
    if (wline.Left(4).CompareNoCase(L"ERR,") == 0) {
        SetRunStatus(RunStatus::Abnormal);
        LogSerial(_T("STATUS"), L"UI => 状態=Abnormal", RGB(140, 90, 180));
        return;
    }

    // 3) ★ STATUS 系をDocでも反映（バナー更新のため）
    if (wline.Left(12).CompareNoCase(L"STATUS,READY") == 0) {
        SetRunStatus(RunStatus::Ready);
        LogSerial(_T("STATUS"), L"UI => 状態=Ready", RGB(140, 90, 180));
        return;
    }
    if (wline.Left(10).CompareNoCase(L"STATUS,RUN") == 0) {
        SetRunStatus(RunStatus::Running);
        LogSerial(_T("STATUS"), L"UI => 状態=Run", RGB(140, 90, 180));
        return;
    }
    if (wline.Left(16).CompareNoCase(L"STATUS,COMPLETE") == 0) {
        SetRunStatus(RunStatus::Complete);
        LogSerial(_T("STATUS"), L"UI => 状態=Complete", RGB(140, 90, 180));
        return;
    }
    if (wline.Left(12).CompareNoCase(L"STATUS,ESTOP") == 0) {
        SetRunStatus(RunStatus::EStop);
        LogSerial(_T("STATUS"), L"UI => 状態=EStop", RGB(140, 90, 180));
        return;
    }

    // 4) その他（OK / EVENT,HOME / EVENT,START など）は Doc では状態を動かさない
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
