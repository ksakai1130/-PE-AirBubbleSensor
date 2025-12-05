//AudioNotifier.h

#pragma once
#include <afxstr.h>

enum class AudioEvent {
    RunStart,
    Estop,
    Error,
    Complete
};

class AudioNotifier {
public:
    AudioNotifier();
    void setMute(bool on);
    bool isMute() const { return m_mute; }
    void loadFromExeFolder();
    void play(AudioEvent e);

    const CString& wavRun() const { return m_wavRun; }
    const CString& wavEstop() const { return m_wavEstop; }
    const CString& wavErr() const { return m_wavErr; }
    const CString& wavComplete() const { return m_wavComplete; }

private:
    void playWavIf(const CString& path);

    bool m_mute{ false };
    CString m_wavRun, m_wavEstop, m_wavErr, m_wavComplete;
};
