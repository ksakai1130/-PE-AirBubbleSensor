// PE250925Doc.h : CPE250925Doc クラスのインターフェイス
#pragma once

#include <array>
#include <vector>
#include <string>
#include "MotionMessages.h"   // ★ RunStatus / WM_APP_* を共通化

// 判定
enum class Judge { OK, NG };

struct WorkViewData {
    CString productNo;
    Judge   ylJudge = Judge::OK;
    Judge   ysJudge = Judge::OK;
    CString ylImagePath;
    CString ysImagePath;

    Judge judge() const {
        return (ylJudge == Judge::OK && ysJudge == Judge::OK) ? Judge::OK : Judge::NG;
    }
};

// 1ページ（=1パレット）
struct PageViewData {
    CString paletteNo;                    // 例: "5120001"
    std::array<WorkViewData, 10> works;   // 10ワーク固定（表示は必要数だけ）
    CString measuredAt;                   // 今は表示しないが互換で残置
};

class CPE250925Doc : public CDocument
{
protected:
    CPE250925Doc() noexcept;
    DECLARE_DYNCREATE(CPE250925Doc)

public: // オーバーライド
    virtual BOOL OnNewDocument() override;
    virtual void Serialize(CArchive& ar) override;
#ifdef SHARED_HANDLERS
    virtual void InitializeSearchContent();
    virtual void OnDrawThumbnail(CDC& dc, LPRECT lprcBounds);
#endif

public:
    virtual ~CPE250925Doc() override;
#ifdef _DEBUG
    virtual void AssertValid() const override;
    virtual void Dump(CDumpContext& dc) const override;
#endif

public:
    // 画面表示の元データ（最大10ページ想定）
    std::vector<PageViewData> m_pages;

    // デバッグ／試作用のダミーデータ生成
    void SeedDummy();

    // ★ここに追加（撮影結果をDocに反映するためのヘルパ）
    void SetWorkResultByIndex(
        int globalIndex,           // 0,1,2,... の通し番号
        const CString& ylPath,     // YL の Albedo パス（空なら変更しない）
        const CString& ysPath);    // YS の Albedo パス（空なら変更しない）

    // ===== 共通ステータス（Ctrl+LでもArduinoでも同じ経路） =====
    // NO-STATUS：Docは致命系（EStop/Abnormal）のみ反映。その他はMainFrmが最終決定。
    RunStatus m_runStatus = RunStatus::Standby;   // 唯一の現在ステータス
    void SetRunStatus(RunStatus st);              // 変化があれば全Viewへ配信
    void OnSerialLine(const std::string& line);   // 受信1行処理（CSV/ASCII）
    void BroadcastStatusToViews(RunStatus st,
        const CString& measuredAt = _T(""));

protected:
    DECLARE_MESSAGE_MAP()

#ifdef SHARED_HANDLERS
    void SetSearchContent(const CString& value);
#endif
};
