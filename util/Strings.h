//Strings.h
#pragma once
#include <string_view>

enum class UiState : int {
    Idle = 0, Ready = 1, Run = 2, Complete = 3, Error = 4, Estop = 5
};

inline std::wstring_view ToJP(UiState s) {
    switch (s) {
    case UiState::Idle:     return L"待機";
    case UiState::Ready:    return L"準備完了";
    case UiState::Run:      return L"運転中";
    case UiState::Complete: return L"検査完了";
    case UiState::Error:    return L"異常";
    case UiState::Estop:    return L"非常停止";
    default:                return L"?";
    }
}
