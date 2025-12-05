//AudioNotifier.cpp

#include "pch.h"
#include "AudioNotifier.h"
#include <mmsystem.h>
#include <filesystem>
#pragma comment(lib, "winmm.lib")

using namespace std;

static CString ExeDir()
{
    wchar_t buf[MAX_PATH]{}; ::GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (wchar_t* last = wcsrchr(buf, L'\\')) *last = L'\0';
    return CString(buf);
}

AudioNotifier::AudioNotifier() { loadFromExeFolder(); }

void AudioNotifier::setMute(bool on) { m_mute = on; }

void AudioNotifier::loadFromExeFolder()
{
    const CString base = ExeDir() + L"\\VOICEVOX\\";
    auto join = [&](const wchar_t* name) -> CString {
        CString p = base + name;
        try {
            if (!std::filesystem::exists(std::wstring(p))) {
                TRACE(L"[WARN] 音声ファイルが見つかりません: %s\n", p.GetString());
            }
        }
        catch (...) {}
        return p;
        };
    m_wavRun = join(L"運転を開始します！.wav");
    m_wavEstop = join(L"緊急停止します.wav");
    m_wavErr = join(L"異常が発生しました！.wav");
    m_wavComplete = join(L"検査が終了しました.wav");
}

void AudioNotifier::play(AudioEvent e)
{
    switch (e) {
    case AudioEvent::RunStart:  playWavIf(m_wavRun);      break;
    case AudioEvent::Estop:     playWavIf(m_wavEstop);    break;
    case AudioEvent::Error:     playWavIf(m_wavErr);      break;
    case AudioEvent::Complete:  playWavIf(m_wavComplete); break;
    }
}

void AudioNotifier::playWavIf(const CString& path)
{
    if (m_mute) return;
    if (!path.IsEmpty()) PlaySound(path, nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
}
