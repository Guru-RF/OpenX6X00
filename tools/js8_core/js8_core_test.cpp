// SPDX-License-Identifier: GPL-3.0-only
#include "js8core/engine.hpp"
#include "js8core/protocol/submode.hpp"

#include <cassert>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <pthread.h>
#include <span>

using namespace js8core;
using namespace std::chrono_literals;

static void decode(bool split) {
    constexpr int turbo = 1 << int(protocol::SubmodeId::C);
    constexpr int ultra = 1 << int(protocol::SubmodeId::I);
    std::mutex lock;
    std::condition_variable ready;
    bool release = false;
    int started = 0, finished = 0, marks = 0, merges = 0;
    EngineCallbacks cb;
    // Block the consumers until several windows have queued. The test doesn't
    // depend on CPU speed or the phase of the UTC clock.
    cb.on_decode_thread_start = [&](std::string_view lane) {
        char name[16];
        assert(pthread_getname_np(pthread_self(), name, sizeof(name)) == 0);
        bool second = lane == "ultra";
        assert((second && split) || lane == "main");
        assert(std::string_view(name) == (second ? "js8-decode-u" : "js8-decode"));
        std::unique_lock hold(lock);
        ++started;
        ready.wait(hold, [&] { return release; });
    };
    cb.on_log = [&](LogLevel level, std::string_view line) {
        if (line.find("decode window merged:") == line.npos) return;
        assert(level == LogLevel::Info);
        merges |= line.starts_with("[ultra] ") ? ultra : turbo;
    };
    cb.on_event = [&](const events::Variant &event) {
        std::lock_guard hold(lock);
        if (std::holds_alternative<events::SyncStart>(event)) ++marks;
        if (auto pass = std::get_if<events::DecodeFinished>(&event)) {
            if (split) assert(pass->submodes == turbo || pass->submodes == ultra);
            else assert(pass->submodes == (turbo | ultra));
            finished |= pass->submodes;
            ready.notify_all();
        }
    };
    EngineConfig cfg;
    cfg.sample_rate_hz = 12000;
    cfg.submodes = turbo | ultra;
    cfg.spectrum_enabled = false;
    cfg.ultra_own_thread = split;
    auto engine = make_engine(cfg, cb, {});
    assert(engine->start());
    if (split) engine->set_sync_stats(true); // also exercise the off default
    std::int16_t silence[1200]{};
    AudioInputBuffer buffer;
    buffer.data = std::as_bytes(std::span(silence));
    buffer.format = {12000, 1, SampleType::Int16};
    for (int i = 0; i < 200; ++i) assert(engine->submit_capture(buffer));
    assert(merges == (split ? (turbo | ultra) : turbo));
    {
        std::unique_lock hold(lock);
        release = true;
        ready.notify_all();
        assert(ready.wait_for(hold, 20s, [&] { return finished == (turbo | ultra); }));
        assert(started == (split ? 2 : 1));
        assert(marks == (split ? 2 : 0));
    }
    engine->stop();
}

int main() {
    decode(false);
    decode(true);
    puts("JS8 decoder checks passed");
}
