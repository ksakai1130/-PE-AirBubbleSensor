#pragma once
//#include <string>
//
//namespace pe_master {
//
//    // 既定 COM 名（必要ならアプリ起動時に上書き）
//    namespace cfg {
//        extern std::wstring kDefaultCom; // 例: L"COM3"
//    }
//
//    // 制御スレッド制御
//    void Start(const std::wstring& com = cfg::kDefaultCom);
//    void Stop();
//    bool IsRunning();
//
//    // SIM / デバッグ用: 「受信したことにする」1行を注入（例: "EVENT,MODE,RUN", "ESTOP", "ERR,..." など）
//    // 起動していない場合に呼んでも安全（内部で無視されます）。
//    void InjectRxLine(const std::string& lineUtf8);
//
//} // namespace pe_master
