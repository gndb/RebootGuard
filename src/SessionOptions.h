#pragma once
#include <windows.h>

// All methods run on the guard's message thread. Nothing is persisted.
class SessionOptions {
    static constexpr ULONGLONG pauseMs = 10ULL * 60 * 1000;
    static constexpr unsigned capacity = 5;
    SYSTEMTIME recent[capacity] = {};
    unsigned count = 0;
    ULONGLONG started = 0;
    bool paused = false;
    bool awake = false;
    EXECUTION_STATE previous = ES_CONTINUOUS;

public:
    bool Awake() const { return awake; }
    bool SetAwake(bool enable, EXECUTION_STATE (WINAPI *setState)(EXECUTION_STATE)) {
        if (enable == awake) return true;
        EXECUTION_STATE flags = enable ? (ES_CONTINUOUS | ES_SYSTEM_REQUIRED) : previous;
        EXECUTION_STATE old = setState(flags);
        if (!old) return false;
        if (enable) previous = old | ES_CONTINUOUS;
        awake = enable;
        return true;
    }

    // Elapsed uptime avoids clock changes and missed timer messages.
    void Pause(ULONGLONG now) { started = now; paused = true; }
    void ClearPause() { paused = false; }
    bool Paused() const { return paused; }
    bool Due(ULONGLONG now) const { return paused && now - started >= pauseMs; }
    unsigned SecondsLeft(ULONGLONG now) const {
        if (!paused || Due(now)) return 0;
        return static_cast<unsigned>((pauseMs - (now - started) + 999) / 1000);
    }

    // Called only on successful countdown cancellation. Newest entry first.
    void Record(const SYSTEMTIME& localTime) {
        if (count < capacity) ++count;
        for (unsigned i = count - 1; i > 0; --i) recent[i] = recent[i - 1];
        recent[0] = localTime;
    }
    unsigned Count() const { return count; }
    const SYSTEMTIME& Recent(unsigned index) const { return recent[index]; }
};
