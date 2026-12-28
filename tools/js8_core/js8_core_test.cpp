// SPDX-License-Identifier: GPL-3.0-only
#include "js8core/engine.hpp"
#include "js8core/protocol/submode.hpp"

#include "alert_rules.hpp"
#include "frame_joiner.hpp"
#include "heard_list.hpp"
#include "js8_logic.h"
#include "msg_kind.hpp"
#include "qso_book.hpp"
#include "tx_engine.hpp"

#include <fstream>
#include <sys/stat.h>
#include <unistd.h>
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

static void messages() {
    using namespace x6100::js8;
    // Restarting the receiver must not reuse an old partial row's ID.
    RxFrame frame;
    frame.type = FRAME_FIRST | FRAME_LAST;
    frame.text = "W1ABC: K2XYZ 73";
    uint32_t first = 0, second = 0;
    MessageAssembler([&](const RxFrame &m) { first = m.msg_id; }).add(frame);
    MessageAssembler([&](const RxFrame &m) { second = m.msg_id; }).add(frame);
    assert(first && second && first != second);
    auto query = plan_message("VE7NHW", "CN89", "n0xyz query call w1abc");
    assert(query.ok() && query.text == "N0XYZ QUERY CALL W1ABC?");
    // Check the decoded frames, not just the input echoed in TxPlan::text.
    for (auto speed : {JS8_SPEED_NORMAL, JS8_SPEED_FAST}) {
        auto cq = plan_message("W1ABC", "FN42", "W1ABC CQ CQ CQ DX FN42", speed);
        assert(cq.ok() && cq.preview == "W1ABC: CQ CQ CQ DX FN42");
        cq = plan_message("W1ABC", "FN42", "CQ CQ CQ FN42AB POTA", speed);
        assert(cq.ok() && cq.preview == "W1ABC: CQ CQ CQ FN42AB POTA");
        cq = plan_message("W1ABC", "FN42", "W1ABC: CQ DX DE W1ABC", speed);
        assert(cq.ok() && cq.preview == "W1ABC: CQ DX DE W1ABC");
        cq = plan_message("W1ABC", "FN42", "CQ CQ CQ FN42", speed);
        assert(cq.ok() && cq.frames.size() == 1 && cq.preview == "W1ABC: @ALLCALL CQ CQ CQ FN42");
    }
    StationList stations;
    stations.add({"W1ABC", "K2XYZ", "K2XYZ GRID DN17", true}, "K2XYZ");
    StationEvent later{"W1ABC", "N0XYZ", "N0XYZ 73"};
    later.when_ms = StationList::EXPIRE_MS + 1;
    stations.add(later, "K2XYZ");
    const auto fresh = stations.sorted(later.when_ms);
    assert(fresh.size() == 1 && fresh[0].grid.empty() && !fresh[0].heard_me);
    assert(stations.heard_before("W1ABC"));
    stations.clear();
    assert(!stations.heard_before("W1ABC"));

    char groups[14];
    js8_groups_normalise("one, @ONE two three", groups, sizeof(groups));
    assert(std::string(groups) == "@ONE @TWO");
    assert(alert_word_hit("K1ABC: (SOTA), 73", "K1ABC", {"SOTA"}) == "SOTA");
    assert(alert_word_hit("K1ABC: @SOTA", "K1ABC", {"SOTA"}).empty());
    assert(alert_word_hit("K1ABC: qrz? de K1ABC", "K1ABC", {"QRZ?"}) == "QRZ?");
    assert(alert_word_hit("K1ABC: TNX 73!", "K1ABC", {"73!"}) == "73!");
    assert(alert_word_hit("K1ABC: QRZ?", "K1ABC", {"QRZ"}) == "QRZ");
    assert(alert_word_hit("K1ABC: QRZ", "K1ABC", {"QRZ?"}).empty());
    assert(find_grid("K2XYZ GRID DN17AB TNX") == "DN17AB");
    assert(find_grid("@ALLCALL CQ CQ FN42") == "FN42");
    assert(find_grid("K2XYZ VISITING FN42").empty());
    QsoTracker qso;
    qso.sent("K2XYZ: W1ABC SNR -12", "K2XYZ", 1000);
    assert(!qso.received("W1ABC", "W1ABC: K2XYZ 73 DEGREES HERE TODAY", true, -6, "K2XYZ", 16000));
    assert(qso.received("W1ABC", "W1ABC: K2XYZ 73 ES GL", true, -6, "K2XYZ", 31000));

    // Start with an absent directory so even root gets a failed write.
    char work[] = "js8-check-XXXXXX";
    assert(mkdtemp(work));
    const std::string dir = std::string(work) + "/data", path = dir + "/js8_inbox.txt";
    auto *box = js8_inbox_open(path.c_str());
    auto *policy = js8_auto_create();
    js8_auto_settings_t settings{};
    settings.my_call = "K2XYZ";
    settings.groups = "@NET";
    settings.autoreply = true;
    js8_stored_t stored;
    js8_auto_result_t reply;
    auto receive = [&](const char *to, const char *body, int checksum) {
        js8_rx_msg_t msg{};
        std::snprintf(msg.from, sizeof(msg.from), "W1ABC");
        std::snprintf(msg.to, sizeof(msg.to), "%s", to);
        std::snprintf(msg.text, sizeof(msg.text), "W1ABC: %s %s", to, body);
        msg.to_group = to[0] == '@';
        msg.to_me = std::string(to) == settings.my_call;
        msg.checksum = checksum;
        js8_process(policy, &msg, &settings, nullptr, 0, "", 5000, box, &stored, &reply);
    };
    receive("@NET", "MSG CHECK IN", 1);
    assert(stored.id == -1 && reply.action == JS8_AUTO_IGNORE);
    receive("@NET", "MSG CHECK IN", 1);
    assert(stored.resend && stored.id == -1 && reply.action == JS8_AUTO_IGNORE);
    assert(mkdir(dir.c_str(), 0700) == 0);
    receive("@NET", "MSG CHECK IN", 1);
    assert(stored.resend && stored.id == 1 && reply.action == JS8_AUTO_SEND);
    std::ifstream file(path);
    std::string line;
    assert(std::getline(file, line) && line.starts_with("# X6100 JS8 inbox v2"));
    assert(std::getline(file, line) && line == "1\t5000\tU\tW1ABC\t@NET\tW1ABC\tCHECK IN");
    assert(!std::getline(file, line));
    js8_inbox_close(box);
    assert(std::rename(path.c_str(), (path + ".tmp").c_str()) == 0);
    box = js8_inbox_open(path.c_str());
    assert(js8_inbox_unread(box) == 1 && access(path.c_str(), F_OK) == 0);
    receive("K2XYZ", "MSG WITHOUT CHECKSUM", 0);
    assert(stored.kind == JS8_STORED_NONE && reply.action == JS8_AUTO_IGNORE);
    auto plan = plan_message("W1ABC", "FN42", "@APRSIS MSG TO:K2XYZ TEST DE SMS");
    assert(plan.ok() && verify_command_checksum(plan.preview) == Checksum::None);
    receive("@APRSIS", "MSG TO: K2XYZ TEST DE SMS", 0);
    assert(stored.kind == JS8_STORED_INBOX && std::string(stored.from) == "APRS");
    assert(reply.action == JS8_AUTO_IGNORE);
    receive("@APRSIS", "MSG TO: K2XYZ ACK04} DE SMS", 0);
    assert(stored.kind == JS8_STORED_APRS_RECEIPT && std::string(stored.text) == "04");
    assert(reply.action == JS8_AUTO_IGNORE);
    receive("@APRSIS", "MSG GATEWAY ONLY", 0);
    assert(stored.kind == JS8_STORED_NONE && reply.action == JS8_AUTO_IGNORE);
    assert(js8_inbox_count(box) == 2);
    js8_auto_destroy(policy);
    js8_inbox_close(box);
    assert(unlink(path.c_str()) == 0);

    const std::string held_path = dir + "/js8_held.txt";
    auto *held = js8_held_open(held_path.c_str());
    int id = js8_held_add(held, "W1ABC", "K2XYZ", "TEST", 1000);
    js8_heard_t heard{"K2XYZ", -1, 5000};
    char notice[64];
    int due;
    auto reminder = [&] { return js8_held_push_due(held, &heard, 1, 5000, notice, sizeof(notice), &due); };
    assert(id > 0 && reminder() && due == id);
    assert(reminder()); // busy transmitter, still due on the next tick
    js8_held_push_sent(held, due, 5000);
    assert(!reminder());
    js8_held_close(held);
    assert(unlink(held_path.c_str()) == 0);
    assert(rmdir(dir.c_str()) == 0);
    assert(rmdir(work) == 0);
}

int main() {
    messages();
    decode(false);
    decode(true);
    puts("JS8 message and decoder checks passed");
}
