#pragma once

struct GuardState {
    bool enabled = false;
    bool polling = false;
    unsigned long error = 0;
    unsigned long cancelled = 0;

    void SetEnabled(bool value, unsigned long privilegeError = 0) {
        enabled = value;
        error = enabled ? privilegeError : 0;
        polling = enabled && !error;
    }
    bool BlocksSession() const { return enabled; }
    void Tick(unsigned long (*cancelPending)()) {
        if (!polling) return;
        unsigned long outcome = cancelPending();
        if (outcome == 0) ++cancelled;
        error = (outcome == 1116) ? 0 : outcome;
        // Access denied or privilege lost. Recheck on the next manual enable.
        if (error == 5 || error == 1314) polling = false;
    }
};
