#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "SessionOptions.h"
#include <cstdio>

static unsigned calls = 0;
static bool fail = false;
static EXECUTION_STATE state = ES_CONTINUOUS;
static EXECUTION_STATE WINAPI FakeSetState(EXECUTION_STATE flags) {
    ++calls;
    if (fail) return 0;
    EXECUTION_STATE previous = state;
    state = flags;
    return previous;
}

#define CHECK(expr) do { if (!(expr)) { std::printf("FAIL line %d: %s\n", __LINE__, #expr); return 1; } } while (0)

int main() {
    SessionOptions options;
    CHECK(!options.Awake() && !options.Paused() && options.Count() == 0);
    CHECK(options.SetAwake(false, FakeSetState) && calls == 0);
    fail = true;
    CHECK(!options.SetAwake(true, FakeSetState) && !options.Awake());
    fail = false;
    CHECK(options.SetAwake(true, FakeSetState) && options.Awake());
    CHECK(state == (ES_CONTINUOUS | ES_SYSTEM_REQUIRED));
    CHECK(options.SetAwake(true, FakeSetState) && calls == 2);
    fail = true;
    CHECK(!options.SetAwake(false, FakeSetState) && options.Awake());
    fail = false;
    CHECK(options.SetAwake(false, FakeSetState) && state == ES_CONTINUOUS);
    state = ES_CONTINUOUS | ES_SYSTEM_REQUIRED;
    CHECK(options.SetAwake(true, FakeSetState));
    CHECK(options.SetAwake(false, FakeSetState) && state == (ES_CONTINUOUS | ES_SYSTEM_REQUIRED));

    // Cross a 32-bit uptime boundary, then simulate a late timer after resume.
    const ULONGLONG start = 0xFFFFFFFFULL - 500;
    CHECK(!options.Due(start) && options.SecondsLeft(start) == 0);
    options.Pause(start);
    CHECK(options.Paused() && options.SecondsLeft(start) == 600);
    CHECK(options.SecondsLeft(start + 1000) == 599);
    CHECK(!options.Due(start + 599999) && options.SecondsLeft(start + 599999) == 1);
    CHECK(options.Due(start + 600000) && options.SecondsLeft(start + 600000) == 0);
    CHECK(options.Due(start + 7200000));
    options.ClearPause();
    CHECK(!options.Paused() && !options.Due(start + 7200000));
    options.Pause(0);
    options.Pause(300000);
    CHECK(!options.Due(600000) && options.SecondsLeft(600000) == 300);
    options.ClearPause();
    CHECK(!options.Due(900000));

    SYSTEMTIME event = {};
    event.wYear = 2026;
    for (WORD day = 1; day <= 7; ++day) {
        event.wDay = day;
        options.Record(event);
        CHECK(options.Count() == (day < 5 ? static_cast<unsigned>(day) : 5u));
    }
    for (unsigned i = 0; i < options.Count(); ++i) {
        CHECK(options.Recent(i).wYear == 2026 && options.Recent(i).wDay == 7u - i);
    }
    CHECK(SessionOptions{}.Count() == 0);
    std::puts("Session options (simulated time and power request): PASS");
    return 0;
}
