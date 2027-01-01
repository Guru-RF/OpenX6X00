/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - host test of the CW Trainer's answers against the real CW decoder (src/cw_decoder, #144); see the
 *  Makefile.
 *
 *  First the rules alone: which characters MorseText marks as our own (MorseText::own), and that the pause between
 *  the trainer's group and the answer is not learned (ElementTimer::turn), the word boundary moving up without it.
 *  Then Learn and Calls end to end: the radio keys a group with the sidetone, the user keys it back, and the decoder
 *  hears both as on the radio, through the app's 11025 Hz audio, the resampler and the capture's 100 ms fragments,
 *  the sound some way behind the key. The trainer's rules are dialog_cw_trainer.c's (tick_cb, on_text, play): its
 *  100 ms timer, GUARD_MS, the end of a short answer (cwt_answer_ms, the trainer's own: src/cw_trainer_answer.h),
 *  NEXT_OK_MS, NEXT_BAD_MS, the own count and a new speed given as the group starts, and cw.cpp hands them to the
 *  receiver before its next block, and the decoder's speed to the trainer after a character. Then the first groups
 *  after the trainer opens, over and over, as the lock finds the tone, and Calls with TX speed Fixed (#270), the
 *  calls at their own speed and the answers at the KEY Speed.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#include "audio_resampler.h"   /* first: the decoder brings <complex>, which liquid.h must see before it is included */

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include "cw_own_tone.h"
#include "cw_trainer_answer.h"
#include "cw_trainer_key.h"
#include "morse_code.h"

namespace cw {
struct ReceiverPeek {
    static const ElementTimer &timer(const Receiver &r) { return r.timer_; }
    static void power(Receiver &r, float power) {
        r.step_noise_ = 1.0f;
        r.detector_step(power);
    }
};
struct ElementTimerPeek {
    static float word_from(const ElementTimer &t) { return t.word_from_; }
    static float dot(const ElementTimer &t) { return t.dot_ms_; }
    static void measure(ElementTimer &t, float mark, float gap) {
        t.close(true, mark, true);
        t.close(false, gap, true);
    }
};
} // namespace cw

static int cases, good;

static void check(bool ok, const char *fmt, ...) {
    va_list ap;

    cases++;
    good += ok;
    printf("%s ", ok ? "  ok " : "  BAD");
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    putchar('\n');
}

/* The trainer's Koch order (dialog_cw_trainer.c): Learn uses the first `level`, a callsign any of them */
static const struct {
    char        c;
    const char *morse;
} koch[] = {
    {'K', "-.-"},   {'M', "--"},    {'R', ".-."},   {'S', "..."},    {'U', "..-"},    {'A', ".-"},   {'P', ".--."},
    {'T', "-"},     {'L', ".-.."},  {'O', "---"},   {'W', ".--"},    {'I', ".."},     {'.', ".-.-.-"}, {'N', "-."},
    {'J', ".---"},  {'E', "."},     {'F', "..-."},  {'0', "-----"},  {'Y', "-.--"},   {',', "--..--"}, {'V', "...-"},
    {'G', "--."},   {'5', "....."}, {'/', "-..-."}, {'Q', "--.-"},   {'9', "----."},  {'Z', "--.."},  {'H', "...."},
    {'3', "...--"}, {'8', "---.."}, {'B', "-..."},  {'?', "..--.."}, {'4', "....-"},  {'2', "..---"},  {'7', "--..."},
    {'C', "-.-."},  {'1', ".----"}, {'D', "-.."},   {'6', "-...."},  {'X', "-..-"},
};
#define KOCH_N ((int)(sizeof(koch) / sizeof(koch[0])))

static const char *morse_of(char c) {
    for (int i = 0; i < KOCH_N; i++) {
        if (koch[i].c == c) return koch[i].morse;
    }
    return "";
}

static int elements_of(const std::string &s) {
    int n = 0;
    for (char c : s) n += (int)strlen(morse_of(c));
    return n;
}

/* ---- MorseText: our own characters ------------------------------------------------------------------------------ */

/* What came out, own characters with a * after them */
struct Out {
    std::string s;
    void        add(const char *t, bool own) {
        s += t;
        if (own) s += '*';
    }
};

static void put_code(cw::MorseText &m, const char *code) {
    for (const char *p = code; *p; p++) {
        if (p != code) m.put(cw::SYM_ELEM_GAP);
        m.put(*p == '.' ? cw::SYM_DIT : cw::SYM_DAH);
    }
}

static void morse_text_rules(void) {
    printf("MorseText: our own characters\n");
    {
        Out           o;
        cw::MorseText m([&](const char *t, bool own) { o.add(t, own); });
        m.own(3);
        put_code(m, "-.-");
        m.put(cw::SYM_WORD_GAP);
        put_code(m, "-.-");
        m.put(cw::SYM_WORD_GAP);
        check(o.s == "K* K ", "our K, a word gap, the user's K: \"%s\"", o.s.c_str());
    }
    {
        Out           o;
        cw::MorseText m([&](const char *t, bool own) { o.add(t, own); });
        m.own(6);
        put_code(m, "-.-");
        m.put(cw::SYM_CHAR_GAP);
        put_code(m, "--");
        bool ended_early = m.own_ended();
        put_code(m, "-");   /* ... the 6th: our last */
        bool ended = m.own_ended(), again = m.own_ended();
        m.put(cw::SYM_CHAR_GAP);   /* the user starts within a word gap: our O ends there, late */
        put_code(m, "-.-");
        m.put(cw::SYM_WORD_GAP);
        check(o.s == "K*O*K " && !ended_early && ended && !again,
              "our KO, the user's K a character gap after it: \"%s\", own_ended once, after our last dah", o.s.c_str());
    }
    {
        Out           o;
        cw::MorseText m([&](const char *t, bool own) { o.add(t, own); });
        m.own(2);
        put_code(m, "..-");   /* our M's first dah in two pieces, as the lock finds the tone */
        m.put(cw::SYM_WORD_GAP);
        put_code(m, "--");
        m.put(cw::SYM_WORD_GAP);
        check(o.s == "U* M ", "our M heard as ..-, one element past the count: still ours, the user's M his: \"%s\"",
              o.s.c_str());
    }
    {
        Out           o;
        cw::MorseText m([&](const char *t, bool own) { o.add(t, own); });
        m.own(2);
        put_code(m, "--");
        m.put(cw::SYM_ELEM_GAP);   /* the user keyed within 1.7 dots of our last dah */
        put_code(m, "-.-");
        m.put(cw::SYM_WORD_GAP);
        check(o.s == "<?>* ", "our M run into the user's K: one character, ours, \"%s\"", o.s.c_str());
    }
    {
        Out           o;
        cw::MorseText m([&](const char *t, bool own) { o.add(t, own); });
        m.own(4);   /* one of our four the decoder missed */
        put_code(m, "-.-");
        m.put(cw::SYM_WORD_GAP);
        put_code(m, "-.-");
        m.put(cw::SYM_WORD_GAP);
        check(o.s == "K* K ", "a dit of ours missed: the word gap ends the count, the user's K is his: \"%s\"",
              o.s.c_str());
    }
    {
        Out           o;
        cw::MorseText m([&](const char *t, bool own) { o.add(t, own); });
        put_code(m, "..-");
        m.own(3);   /* the group starts before the end of the user's last answer came out */
        m.put(cw::SYM_WORD_GAP);
        put_code(m, "-.-");
        m.put(cw::SYM_WORD_GAP);
        check(o.s == "U K* ", "a word gap before any of ours ends nothing: \"%s\"", o.s.c_str());
    }
    {
        Out           o;
        cw::MorseText m([&](const char *t, bool own) { o.add(t, own); });
        m.own(3);
        put_code(m, "-.-");
        m.own(0);   /* the count ended (stop_round) before the decoder ended the character */
        m.put(cw::SYM_WORD_GAP);
        put_code(m, "-");
        m.put(cw::SYM_WORD_GAP);
        check(o.s == "K* T ", "own(0): the character started keeps its mark, the next is not ours: \"%s\"", o.s.c_str());
    }
}

/* ---- The table: letters of other languages (#265) ---------------------------------------------------------------- */

/* The decoder's text for each code (MorseText, with the table), and the keyer's code for each text (morse_find, as
 * cw_encoder.c and cw_beacon.c take it) */
static void table_rules(void) {
    printf("The table: letters of other languages\n");
    {
        Out           o;
        cw::MorseText m([&](const char *t, bool own) { o.add(t, own); });
        for (const char *code : {".--.-", ".-.-", "---.", "..--", "..-..", "--.--", "----", ".-.-.", ".-.-.-", "..--.."}) {
            put_code(m, code);
            m.put(cw::SYM_CHAR_GAP);
        }
        m.put(cw::SYM_WORD_GAP);
        check(o.s == "\xc3\x85\xc3\x84\xc3\x96\xc3\x9c\xc3\x89\xc3\x91" "CH<AR>.? ",
              "decoded: .--.- .-.- ---. ..-- ..-.. --.-- ---- as \"\xc3\x85\xc3\x84\xc3\x96\xc3\x9c\xc3\x89\xc3\x91" "CH\", the "
              "prosign and the signs that start the same as they were: \"%s\"", o.s.c_str());
    }
    {
        static const struct {
            const char *text, *morse;
        } t[] = {
            {"\xc3\x85KE", ".--.-"}, {"\xc3\xa5ke", ".--.-"},    /* Å, å as Å */
            {"\xc3\xa4", ".-.-"},     {"\xc3\xb6", "---."},      {"\xc3\xbc", "..--"},
            {"\xc3\xa9", "..-.."},    {"\xc3\xb1", "--.--"},
            {"CHARLIE", "-.-."},     {"ch", "-.-."},           /* C and H, not CH's ---- */
            {"<ar>", ".-.-."},       {"a", ".-"},
            {"\xc3\x98", nullptr},    {"\xc3\x9f", nullptr},     /* Ø and ß: no sign */
            {"\xc3", nullptr},         {"\xc3\xb7", nullptr},     /* half a letter; the division sign is no small letter */
        };
        std::string bad;

        for (const auto &c : t) {
            const cw_characters_t *k = morse_find(c.text);

            if (c.morse ? !k || strcmp(k->morse, c.morse) : k != nullptr) bad += std::string(" ") + c.text;
        }
        /* every text the decoder shows keys as the code it came from, the first of a text's codes (! <ERR>); CH, two
         * letters, aside */
        for (const cw_characters_t *e = cw_characters; e->morse; e++) {
            const cw_characters_t *first = cw_characters;

            while (strcmp(first->character, e->character)) first++;
            if (strcmp(e->character, "CH") && morse_find(e->character) != first) bad += std::string(" ") + e->character;
        }
        check(bad.empty(), "keyed: Å Ä Ö Ü É Ñ by their codes, small ones as capitals, CH as C and H, Ø ß and half a "
              "letter as nothing, the table's own texts by their codes%s", bad.c_str());
    }
}

/* ---- ElementTimer: the pause between the turns ------------------------------------------------------------------- */

/* Keys a code into the timer at `dot` ms in its 8 ms steps, the edges on the steps; the symbols go to m. As
 * Receiver::detector_step does, our own elements are not learned, and after our own last one the timer is told of
 * the turn */
static void time_code(cw::ElementTimer &t, cw::MorseText &m, const char *code, int dot, int gap_after) {
    auto step = [&](int dir) {
        if (m.owning()) t.ours();
        cw::Sym s = t.step(dir, 0.0f);
        if (s != cw::SYM_NONE) {
            m.put(s);
            if (m.own_ended()) t.turn();
        }
    };
    for (const char *p = code; *p; p++) {
        int on = (*p == '.' ? 1 : 3) * dot, off = p[1] ? dot : gap_after;
        for (int ms = 0; ms < on; ms += cw::STEP_MS) step(ms == 0 ? 1 : 0);
        for (int ms = 0; ms < off; ms += cw::STEP_MS) step(ms == 0 ? -1 : 0);
    }
}

/* 30 groups of one K at 20 WPM, the user's K 400 ms after it (before the decoder's end of text, 8.5 dots), then 2 s
 * of silence; the word boundary at the end, and what came out */
static float turns(bool own, std::string &text) {
    cw::ElementTimer t;
    Out              o;
    cw::MorseText    m([&](const char *s, bool own) { o.add(s, own); });

    for (int i = 0; i < 30; i++) {
        if (own) m.own(3);
        time_code(t, m, "-.-", 60, 400);
        time_code(t, m, "-.-", 60, 2000);
    }
    text = o.s;
    return cw::ElementTimerPeek::word_from(t);
}

static void element_timer_rules(void) {
    std::string a, b, want;
    float       before = turns(false, a), after = turns(true, b);

    printf("ElementTimer: the pause before the answer\n");
    size_t apart = a.find("KK") == std::string::npos ? 30 : a.find("KK") / 4;   /* groups "K K " before it */
    check(before > 400.0f && apart == 8,
          "learned, the 400 ms pauses moved the word boundary from 300 ms (5 dots) to %.0f ms: from the 9th group on "
          "our K and the answer one word, %zu groups apart before (#144)", before, apart);
    for (int i = 0; i < 30; i++) want += "K* K ";
    check(after <= 330.0f && b == want, "a turn, not learned: the word boundary %.0f ms, every group \"K* K \"", after);

    /* The trainer keys down to 5 WPM, the decoder on the band stops at 10 */
    cw::ElementTimer r;
    r.expect(5);
    float band = r.wpm();
    r.trainer_range(true);
    r.expect(5);
    float open = r.wpm();
    r.trainer_range(false);
    float closed = r.wpm();
    check(std::fabs(band - 10.0f) < 0.01f && std::fabs(open - 5.0f) < 0.01f && std::fabs(closed - 10.0f) < 0.01f,
          "the speed range: 5 WPM given, on the band %.1f WPM, with the trainer open %.1f, after it closed %.1f", band,
          open, closed);
}

/* ---- Reception on the band -------------------------------------------------------------------------------------- */

/* Drive the detector at its 8 ms cadence with a fixed noise reference. Carry fractional steps between elements
 * so that a 30 ms dot stays 30 ms on average. Count every delivered step, including those held for a new word. */
static void rx_words(int initial_wpm, const char *first, int first_wpm, const char *second, int second_wpm,
                     const char *want) {
    std::string  text;
    int          sent = 0, delivered = 0, elapsed = 0;
    cw::Receiver rx([&](const char *s, bool) { text += s; }, [](bool) {}, [&]() { delivered++; });

    auto key = [&](bool down, int ms) {
        elapsed += ms;
        while (sent * cw::STEP_MS < elapsed) {
            cw::ReceiverPeek::power(rx, down ? 100.0f : 0.0f);
            sent++;
        }
    };
    auto word = [&](const char *s, int wpm) {
        int dot = cw::PARIS_MS / wpm;
        for (; *s; s++) {
            for (const char *p = morse_of(*s); *p; p++) {
                key(true, *p == '.' ? dot : 3 * dot);
                key(false, dot);
            }
            key(false, 2 * dot);
        }
        key(false, 4 * dot);
    };

    rx.set_floor_db(8.0f);
    key(false, 1000);   /* let the detector measure the floor */
    rx.expect(initial_wpm);
    word(first, first_wpm);
    if (second) word(second, second_wpm);
    key(false, 1000);

    int target = second ? second_wpm : first_wpm;
    check(text == want && std::fabs(rx.wpm() - target) < 0.08f * target && delivered == sent,
          "started at %d WPM, expected \"%s\" at %d WPM, got \"%s\" at %.1f WPM, %d/%d steps",
          initial_wpm, want, target, text.c_str(), rx.wpm(), delivered, sent);
}

static void rx_timing_rules(void) {
    printf("CW receive timing\n");

    /* DE at 20 WPM, then a dash split by a fade. Repeated estimates from the same short gap used to take
     * the speed to 50 WPM by the end of the character. The split dash itself may still be read as two dots. */
    cw::ElementTimer fade;
    auto pair = [&](int mark, int gap) { cw::ElementTimerPeek::measure(fade, mark, gap); };
    pair(180, 60);
    pair(60, 60);
    pair(60, 180);
    pair(60, 420);
    pair(84, 20);
    pair(84, 176);
    check(std::fabs(fade.wpm() - 20.0f) < 2.0f, "one split dash at 20 WPM, estimate %.1f WPM", fade.wpm());

    /* Leave the cursor halfway through the gap history, then fill half of it again at the new speed. */
    cw::ElementTimer spacing;
    for (int i = 0; i < 8; i++) cw::ElementTimerPeek::measure(spacing, 60, 400);
    float before = cw::ElementTimerPeek::word_from(spacing);
    spacing.expect(40);
    for (int i = 0; i < 8; i++) cw::ElementTimerPeek::measure(spacing, 30, 210);
    float after = cw::ElementTimerPeek::word_from(spacing);
    check(before > 500 && after > 275 && after < 325,
          "20 to 40 WPM, word boundary %.1f ms before, %.1f ms after eight new gaps", before, after);

    rx_words(20, "CQ", 20, "CQ", 40, "CQ CQ ");
    rx_words(20, "CQ", 40, "CQ", 20, "CQ CQ ");
    rx_words(46, "VVV", 15, nullptr, 0, "VVV ");
    rx_words(20, "E", 20, nullptr, 0, "E ");   /* silence must drain a single mark */
}

/* ---- The answer: a place for every character -------------------------------------------------------------------- */

static void answer_rules(void) {
    char        h[32] = "", shown[3 * 32], small[6];
    std::string want  = std::string("K") + CWT_NO_CHAR + CWT_NO_CHAR + "?R";

    for (const char *t : {"K", "<?>", "<AR>", "?", "R"}) cwt_answer_add(h, sizeof(h), t);
    printf("The answer: one place a character\n");
    check(want == h, "K, a code in no table, a prosign, ? and R from the decoder: \"%s\", the ? only for the ?", h);
    cwt_answer_shown(h, shown, sizeof(shown));
    cwt_answer_shown(h, small, sizeof(small));
    check(strcmp(shown, "K<?><?>?R") == 0 && strcmp(small, "K<?>") == 0,
          "shown as \"%s\", a place with no character as the decoder panel's <?>, the ? as ?; in 6 bytes whole places "
          "only, \"%s\"", shown, small);

    char        w[8] = "";
    std::string two  = std::string() + CWT_NO_CHAR + CWT_NO_CHAR + "E";

    for (const char *t : {"\xc3\x85", "CH", "E"}) cwt_answer_add(w, sizeof(w), t);
    check(two == w, "\xc3\x85 and CH (#265): one place each, no character of a group: \"%s\"", w);
}

/* ---- Learn and Calls, end to end --------------------------------------------------------------------------------- */

/* dialog_cw_trainer.c */
#define TIMER_MS    100
#define GUARD_MS    600
#define NEXT_OK_MS  1000
#define NEXT_BAD_MS 2500

static const double RATE   = 11025.0;   /* the app's audio: AUDIO_CAPTURE_RATE / AUDIO_DECIM */
static const int    FRAG   = 1102;      /* the capture's fragments, AUDIO_RATE_MS (100 ms) */
static const double TONE   = 700.0;     /* KEY Tone */
static const double SIDE   = 0.3;       /* the sidetone's level */
static const double NOISE  = 1e-3;
static const double EDGE   = 4.0;       /* ms, raised cosine */

struct Mark {
    double on, off;   /* sound time, ms */
};

struct Scenario {
    const char *what;
    int         wpm;
    double      delay;          /* key to sound in the capture, ms (and the fragments on top) */
    int         level, group;   /* Learn; group 0: Calls */
    int         rounds;
    double      react_min, react_max;   /* the user's answer after the group's sound ended, ms */
    int         user_wpm = 0;   /* a straight key at this speed (as exact), 0: the keyer, at the key speed */
    int         first    = 0;   /* Learn draws from the level's characters from this one on */
    bool        garble   = false;   /* the user keys every ? with a dit too many, ..--..., in no table */
    double      ratio    = 3.0;     /* KEY Ratio, dah to dit: the encoder's group and the keyer's answer */
    double      pause    = 0;       /* dots the user waits after the answer's first character, past its gap */
    int         tx_wpm   = 0;       /* Calls with TX speed Fixed (#270): the KEY Speed, the user's keyer, the calls
                                     * at their own speed; 0 Follows, the KEY Speed set to each call's */
    int         x6200    = 0;       /* the X6200's audio (#718): 1 raised by the TX state, 2 by cw_own_gate() */
    int         key_vol  = 40;
    double      band_db  = -42;     /* the band's noise in receive, dBFS */
    double      band_hz  = 500;     /* ... and its width, around the KEY Tone */
    double      qsk      = 100;     /* QSK time, ms: how long the base stays in TX after a key-up */
    double      tone_db  = 10;      /* the sidetone over cw_own_tone_db(), 10 on the recording in #718 */
    bool        open_base = false;  /* x6200_bb_fw mixes the sidetone with RX throughout training */
};

struct Result {
    int   own_answers = 0;   /* answers holding our own character */
    int   into_answer = 0;   /* groups started while the user was still keying */
    int   wrong       = 0;
    int   guard_lost  = 0;   /* ... of them with the user's first character inside GUARD_MS (as before #144) */
    int   late_own    = 0;   /* our own characters the decoder ended past GUARD_MS: once taken for the answer */
    int   rounds      = 0;
    bool  finished    = false;
    float word_dots   = 0;   /* the word boundary at the end, in dots */
    float wpm_end     = 0;   /* the decoder's speed at the end */
    int   key_wpm     = 0;   /* ... and the key's (Calls moves it, but with TX speed Fixed) */
    int   call_top    = 0;   /* the fastest call's speed (Calls) */
    int   garbled     = 0;   /* groups whose answer the user garbled (Scenario::garble) */
    int   garbled_ok  = 0;   /* ... counted right */
    int   garbled_no  = 0;   /* ... heard as no character where the ? was */
};

static Result learn(const Scenario &sc, unsigned seed) {
    std::mt19937      rng(seed);
    std::vector<Mark> marks;
    Result            r;
    auto              urand = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(rng); };
    std::normal_distribution<double> gauss(0.0, 1.0);

    struct Text {
        std::string s;
        bool        own;
        int         wpm;   /* the decoder's speed after it (cw.cpp on_text: cw_decoder_wpm) */
    };
    std::vector<Text> texts;
    cw::Receiver      rx([&](const char *t, bool own) { texts.push_back({t, own, (int)lroundf(rx.wpm())}); },
                         [](bool) {});
    cw::AudioResampler rs(RATE);
    rx.set_floor_db(8.0f);
    rx.set_band(TONE - 250.0, TONE + 250.0);
    rx.trainer_range(true);   /* cw.cpp: the trainer is open, before its first block */

    enum { READY, PLAYING, LISTEN, RESULT } st = READY;
    std::string target, heard;
    int         key = sc.tx_wpm > 0 ? sc.tx_wpm : sc.wpm;   /* the KEY Speed: the keyer's, the answer's */
    int         heard_n = 0, wpm = sc.wpm, own_req = -1, wpm_req = 0, told_wpm = 0, wpm_seen = 0;
    bool        heard_end = false, last_ok = false, own_taken = false, lost = false, garbled = false;
    double      idle = 0, listen_t = 0, last_rx_t = 0, result_t = 0, user_first_end = 1e12, user_last = -1;

    /* play(): the own count, the speed when it is new (the slower of the group's and the KEY Speed), then the
     * encoder at the group's speed (cw_encoder.c send_morse); the user keys it back at the KEY Speed */
    auto play = [&](double t) {
        if (sc.group > 0) {
            target.clear();
            for (int i = 0; i < sc.group; i++) target += koch[sc.first + rng() % (sc.level - sc.first)].c;
        } else {   /* a callsign of new_call()'s shape */
            static const char *const pre[] = {"DL#", "ON#", "G#", "EA8", "IK2", "VK#", "W#", "9A#", "HB9", "2E0"};
            target = pre[rng() % 10];
            for (char &c : target)
                if (c == '#') c = '0' + rng() % 10;
            for (int n = rng() % 5 < 2 ? 2 : 3; n > 0; n--) target += 'A' + rng() % 26;
            if (rng() % 10 == 0) target += "/P";
        }
        heard.clear();
        heard_n   = 0;
        heard_end = false;
        own_taken = lost = false;
        if (user_last >= 0 && t + sc.delay < user_last + 3 * 1200.0 / key) r.into_answer++;
        own_req    = elements_of(target);
        r.call_top = std::max(r.call_top, wpm);
        if (std::min(wpm, key) != told_wpm) wpm_req = told_wpm = std::min(wpm, key);

        double dit = 1200.0 / wpm, dah = sc.ratio * dit, k = t;   /* the character gap a dah too (send_morse) */
        for (char c : target) {
            for (const char *p = morse_of(c); *p; p++) {
                double el = *p == '.' ? dit : dah;
                marks.push_back({k + sc.delay, k + el + sc.delay});
                k += el + dit;
            }
            k += dah - dit;
        }
        idle = k;

        /* the user hears the end of it at once, the capture the sound later; keyed back with the keyer: exact,
         * its dahs at KEY Ratio (a straight key's 3 dots), the character gaps the user's own 3 dots */
        double u = marks.back().off - sc.delay + urand(sc.react_min, sc.react_max);
        double udit = 1200.0 / (sc.user_wpm > 0 ? sc.user_wpm : key), udah = (sc.user_wpm > 0 ? 3 : sc.ratio) * udit;
        garbled     = sc.garble && target.find('?') != std::string::npos;
        for (size_t i = 0; i < target.size(); i++) {
            for (const char *p = garbled && target[i] == '?' ? "..--..." : morse_of(target[i]); *p; p++) {
                double el = *p == '.' ? udit : udah;
                marks.push_back({u + sc.delay, u + el + sc.delay});
                u += el + udit;
            }
            if (i == 0) user_first_end = marks.back().off;
            u += 2 * udit;
            if (i == 0) u += sc.pause * udit;
        }
        user_last = marks.back().off;
        st        = PLAYING;
        r.rounds++;
    };

    auto sound = [&](double ms) {
        double a = 0.0;
        for (size_t i = marks.size(); i-- > 0 && marks.size() - i <= 64;) {
            const Mark &m = marks[i];
            if (ms < m.on || ms > m.off) continue;
            double x = 1.0;
            if (ms < m.on + EDGE) x = 0.5 - 0.5 * cos(M_PI * (ms - m.on) / EDGE);
            if (ms > m.off - EDGE) x = std::min(x, 0.5 - 0.5 * cos(M_PI * (m.off - ms) / EDGE));
            a = std::max(a, x);
        }
        return a;
    };

    /* The X6200's base: in TX from a key-down to QSK time after the key-up, in the sound's time */
    auto tx_at = [&](double ms) {
        for (size_t i = marks.size(); i-- > 0 && marks.size() - i <= 64;)
            if (ms >= marks[i].on - 8.0 && ms < marks[i].off + sc.qsk) return true;
        return false;
    };
    /* the band's noise through the CW filter: a resonator, its power 1 */
    const double pole = exp(-M_PI * sc.band_hz / RATE), turn = 2.0 * pole * cos(2.0 * M_PI * TONE / RATE);
    double       y1 = 0, y2 = 0;
    const double unit = sqrt((1 - pole * pole) * (1 + pole * pole * pole * pole - 2 * pole * pole * cos(4.0 * M_PI * TONE / RATE)) /
                             (1 + pole * pole));
    /* x6200_bb_fw 1.2.4-rfg10: Sdr_CW_SetSidetoneVolume at the host DAC's fixed -10 dB
     * (app_radio_state.c), before any analogue gain. Volume zero mutes the sidetone. */
    const double side = sc.open_base ? (sc.key_vol ? pow(10.0, (0.5 * (sc.key_vol - 57) - 10) / 20.0) : 0.0)
                                     : sqrt(2.0) * pow(10.0, (cw_own_tone_db(sc.key_vol) + sc.tone_db) / 20.0);
    const auto levels = cw_own_levels(sc.key_vol, sc.open_base);
    cw_own_gate_t gate;
    cw_own_gate_init(&gate, TONE, RATE);

    std::vector<float> buf(FRAG);
    long               n = 0;
    double             tick = 1000.0;
    bool               done = false;

    while (!done && n < (long)(RATE * 3600)) {
        if (st == LISTEN && !heard_n && tick > user_last + 10000) break;   /* nothing heard after the last mark */
        double t1 = 1000.0 * (n + FRAG) / RATE;

        /* tick_cb, up to the end of this fragment */
        for (; tick <= t1 && !done; tick += TIMER_MS) {
            if (st == READY) {
                if (tick >= 3000) play(tick);   /* Start, a while after the trainer opened */
            } else if (st == PLAYING && tick >= idle) {   /* the answer next, at the KEY Speed */
                st       = LISTEN;
                listen_t = last_rx_t = tick;
                if (key != told_wpm) wpm_req = told_wpm = key;
            } else if (st == LISTEN && heard_n > 0 &&
                       (heard_n >= (int)target.size() || heard_end ||
                        tick - last_rx_t > cwt_answer_ms(key, wpm_seen, sc.ratio))) {
                last_ok = heard == target;
                r.own_answers += own_taken;
                if (garbled) {
                    std::string no = target;
                    std::replace(no.begin(), no.end(), '?', CWT_NO_CHAR);
                    r.garbled++;
                    r.garbled_ok += last_ok;
                    r.garbled_no += heard == no;
                }
                if (!last_ok) {
                    r.wrong++;
                    r.guard_lost += lost;
                    if (!garbled)
                        printf("        group %d: \"%s\" heard as \"%s\"%s\n", r.rounds, target.c_str(),
                               heard.c_str(), lost ? " (its first character inside GUARD_MS)" : "");
                }
                st       = RESULT;
                result_t = tick;
            } else if (st == RESULT && tick - result_t > (last_ok ? NEXT_OK_MS : NEXT_BAD_MS)) {
                if (r.rounds == sc.rounds) {
                    done = true;
                } else {
                    /* Calls: right +1 WPM, wrong -1, 10 to 50; the KEY Speed with them but with TX speed Fixed */
                    if (sc.group == 0) wpm = std::clamp(wpm + (last_ok ? 1 : -1), 10, 50);
                    if (sc.tx_wpm == 0) key = wpm;
                    play(tick);
                }
            }
        }

        /* the audio thread (cw.cpp): cw_trainer_speed's and cw_trainer_own's before the block, then the block */
        if (wpm_req > 0) {
            rx.expect(wpm_req);
            wpm_req = 0;
        }
        if (own_req >= 0) {
            rx.own(own_req);
            own_req = -1;
        }
        for (int i = 0; i < FRAG; i++, n++) {
            double ms = 1000.0 * n / RATE;
            if (sc.x6200) {
                double y = unit * gauss(rng) + turn * y1 - pole * pole * y2;

                y2 = y1;
                y1 = y;
                bool   tx = tx_at(ms);
                double s  = 0;
                for (int k = 0; k < 4; k++) {   /* the codec's 16 bits, at its 44.1 kHz */
                    double v = tx && !sc.open_base ? 4e-6 * gauss(rng) : pow(10.0, sc.band_db / 20.0) * y;
                    if (tx) v += side * sound(ms) * sin(2.0 * M_PI * TONE * (n + k / 4.0) / RATE);
                    s += std::round(v * 32768.0) / 32768.0 / 4.0;
                }
                buf[i] = (float)s;
                if (sc.x6200 == 2)
                    buf[i] = cw_own_gate(&gate, buf[i], levels);
                continue;
            }
            buf[i]    = (float)(SIDE * sound(ms) * sin(2.0 * M_PI * TONE * n / RATE) + NOISE * gauss(rng));
        }
        if (sc.x6200 == 1 && tx_at(t1 + sc.delay))   /* the state as the block comes: the sound's is sc.delay later */
            for (float &x : buf) x = cw_own_tone_apply(x, cw_own_tone_gain(sc.key_vol));
        size_t seen = texts.size();
        rs.process(buf.size(), buf.data(), rx);

        /* on_text, as the fragment's text reaches the LVGL thread, and on_wpm after it */
        for (; seen < texts.size(); wpm_seen = texts[seen].wpm, seen++) {
            const Text &e     = texts[seen];
            bool        guard = st == LISTEN && t1 - listen_t < GUARD_MS;
            if (e.own) {
                r.late_own += st == LISTEN && !guard;
                continue;
            }
            if (st != LISTEN) continue;
            if (guard) {
                lost |= e.s != " " && t1 >= user_first_end;
                continue;
            }
            if (e.s != " " && t1 < user_first_end) own_taken = true;   /* it cannot be the user's yet */
            last_rx_t = t1;
            if (e.s == " ") {
                heard_end = cwt_space_ends(sc.group == 0, heard_n);
            } else if (heard_n < (sc.group == 0 ? 12 : 6)) {
                char h[32];   /* the trainer's heard[] */
                snprintf(h, sizeof(h), "%s", heard.c_str());
                cwt_answer_add(h, sizeof(h), e.s.c_str());
                heard = h;
                heard_n++;
            }
        }
    }
    const cw::ElementTimer &et = cw::ReceiverPeek::timer(rx);
    r.word_dots = cw::ElementTimerPeek::word_from(et) / cw::ElementTimerPeek::dot(et);
    r.wpm_end   = et.wpm();
    r.key_wpm   = key;
    r.finished  = done;
    if (!done) printf("        stopped after %d groups: no answer heard\n", r.rounds);
    return r;
}

static void end_to_end(void) {
    static const Scenario all[] = {
        {"Learn, group 1, level 2", 10, 30, 2, 1, 40, 300, 1200},
        {"Learn, group 1, level 2", 12, 30, 2, 1, 40, 300, 1200},
        {"Learn, group 1, level 2, answers late", 12, 30, 2, 1, 40, 800, 2000},
        {"Learn, group 1, level 2, sound 80 ms later", 15, 80, 2, 1, 40, 300, 1200},
        {"Learn, group 1, level 2", 20, 30, 2, 1, 120, 300, 1200},
        {"Learn, group 1, level 2, sound 150 ms later", 20, 150, 2, 1, 40, 300, 1200},
        {"Learn, group 1, level 2", 30, 30, 2, 1, 40, 300, 1200},
        {"Learn, group 1, all 40", 12, 30, 40, 1, 40, 300, 1200},
        {"Learn, group 1, all 40, sound 100 ms later", 18, 100, 40, 1, 60, 300, 1200},
        {"Learn, group 1, all 40", 25, 30, 40, 1, 40, 300, 1200},
        {"Learn, group 3, level 10", 15, 30, 10, 3, 40, 300, 1200},
        {"Learn, group 5, level 20", 12, 30, 20, 5, 40, 300, 1200},
        {"Learn, group 5, all 40", 20, 30, 40, 5, 40, 300, 1200},
        {"Calls, +1 WPM a call, from", 15, 30, 0, 0, 20, 400, 1200},
        /* a last character of 19 dots (0 ,) and the decoder's end of it, 3.3 s at 10 WPM: once past a fixed 3 s */
        {"Learn, group 5, all 40", 10, 30, 40, 5, 40, 300, 1200},
        /* the answer slower than the key speed: the end of a short answer by the decoder's speed, not the key's */
        {"Learn, group 3, all 40, a straight key at 10 WPM, KEY Speed", 14, 130, 40, 3, 40, 300, 1200, 10},
        /* the lowest key speed, the decoder down to it (trainer_range); answered 2 dots after the group or later
         * (sooner the answer runs into it, see MorseText) */
        {"Learn, group 1, all 40, answers after 2 dots", 5, 30, 40, 1, 40, 500, 1400},
        {"Learn, group 5, all 40, answers after 2 dots", 5, 130, 40, 5, 20, 500, 1400},
        /* a long KEY Ratio at the slow speeds: dahs of 800-1080 ms, once past the key detector's carrier floor after
         * 480 ms (KeyDetector::trainer_range) */
        {"Learn, group 5, all 40, KEY Ratio 4.5, answers after 2 dots", 5, 130, 40, 5, 20, 500, 1400, 0, 0, false, 4.5},
        {"Learn, group 3, all 40, KEY Ratio 4, answers after 2 dots", 6, 30, 40, 3, 40, 500, 1400, 0, 0, false, 4.0},
        /* a 0 at Ratio 4.5 (26.5 dots) and the decoder's end of it: once past 30 dots (cwt_answer_ms) */
        {"Learn, group 5, all 40, KEY Ratio 4.5", 10, 30, 40, 5, 40, 300, 1200, 0, 0, false, 4.5},
    };

    printf("Learn and Calls: the radio's group and the user's answer, through the decoder\n");
    for (const Scenario &sc : all) {
        Result r = learn(sc, 1);
        int    other = r.wrong - r.guard_lost;   /* wrong for another reason */

        check(r.finished && r.own_answers == 0 && r.into_answer == 0 && other == 0 && r.word_dots <= 5.5f,
              "%s, %d WPM: %d groups, our own character the answer %d times (late from the decoder %d times), a group "
              "into the answer %d, answers wrong %d (%d inside GUARD_MS), word boundary %.1f dots",
              sc.what, sc.wpm, r.rounds, r.own_answers, r.late_own, r.into_answer, r.wrong, r.guard_lost, r.word_dots);
    }
}

/* An answer the decoder cannot read is no character, not "?": in groups of 3 8 B and ? (the last four of level 32) the
 * user keys every ? with a dit too many. Once it came out as "?" and counted right */
static void no_character(void) {
    printf("An answer that is no character\n");
    for (int group : {1, 3}) {
        Scenario sc = {"Learn, 3 8 B ?, the ? keyed ..--...", 15, 30, 32, group, 40, 300, 1200};
        sc.first    = 28;
        sc.garble   = true;
        Result r    = learn(sc, 1);
        int    other = r.wrong - r.guard_lost - (r.garbled - r.garbled_ok);   /* wrong for another reason */

        check(r.finished && r.garbled > 0 && r.garbled_ok == 0 && r.garbled_no == r.garbled && other == 0,
              "%s, group %d, %d WPM: %d groups, %d with a ? keyed so: counted right %d times, the ? heard as no "
              "character %d times; other answers wrong %d", sc.what, group, sc.wpm, r.rounds, r.garbled, r.garbled_ok,
              r.garbled_no, other);
    }
}

/* The first groups after the trainer opens, over and over: the lock finds the tone with the first one, and a dah can
 * come in pieces then; the trainer's count runs out inside its last character, and the decoder learning the pieces
 * took the speed to 50 WPM. 4 groups a run, the sound 30-250 ms behind the key, 4 seeds, at 10, 12 and 15 WPM (faster,
 * the decoder ends the radio's last character inside GUARD_MS anyway) */
static void first_groups(void) {
    static const struct {
        const char *what;
        int         level, group;
        int         tx_wpm = 0;
    } kinds[] = {
        {"Learn, group 1, level 2", 2, 1},
        {"Learn, group 1, all 40", 40, 1},
        {"Learn, group 3, level 10", 10, 3},   /* level 10: no character of 5 or 6 elements */
        {"Calls", 0, 0},
        {"Learn, group 3, all 40", 40, 3},     /* with them: a fixed 3 s cut the answer at 10 WPM (cwt_answer_ms) */
        {"Calls, TX speed Fixed at 25 WPM", 0, 0, 25},   /* the decoder at the call's speed, then at the answer's */
    };

    printf("The first 4 groups after the trainer opens, the lock finding the tone\n");
    for (const auto &k : kinds) {
        int runs = 0, own = 0, into = 0, other = 0, lost = 0, stuck = 0, off = 0;
        for (int wpm : {10, 12, 15}) {
            for (double delay : {30.0, 60.0, 90.0, 130.0, 170.0, 210.0, 250.0}) {
                for (unsigned seed = 1; seed <= 4; seed++) {
                    Scenario sc = {k.what, wpm, delay, k.level, k.group, 4, 300, 1200};
                    sc.tx_wpm   = k.tx_wpm;
                    Result   r  = learn(sc, seed);
                    runs++;
                    own += r.own_answers;
                    into += r.into_answer;
                    other += r.wrong - r.guard_lost;
                    lost += r.guard_lost;
                    stuck += !r.finished;
                    off += std::fabs(r.wpm_end - r.key_wpm) > 0.25f * r.key_wpm;
                }
            }
        }
        check(own == 0 && into == 0 && other == 0 && stuck == 0 && off == 0,
              "%s, 10-15 WPM, %d runs: our own character the answer %d times, a group into the answer %d, answers "
              "wrong %d (and %d inside GUARD_MS), no answer heard %d, the decoder's speed off at the end %d",
              k.what, runs, own, into, other, lost, stuck, off);
    }
}

/* Calls: the user waits a word gap or longer after the call's first character ("N 2JAH"), the decoder giving a space
 * there: one answer still, the space left out, right. Up to v0.3.9 the space ended it, "N" judged against the call
 * (#202) */
static void call_pauses(void) {
    printf("Calls, a pause inside the answer\n");
    for (double pause : {8.0, 15.0, 22.0}) {
        for (int wpm : {12, 20}) {
            Scenario sc = {"Calls, a pause after the first character", wpm, 30, 0, 0, 20, 400, 1200};
            sc.pause    = pause;
            Result r    = learn(sc, 1);
            int    other = r.wrong - r.guard_lost;

            check(r.finished && r.own_answers == 0 && r.into_answer == 0 && other == 0,
                  "%s, %.0f dots, from %d WPM: %d calls, answers wrong %d (%d inside GUARD_MS), our own character the "
                  "answer %d times", sc.what, pause, wpm, r.rounds, r.wrong, r.guard_lost, r.own_answers);
        }
    }
}

/* Calls with TX speed Fixed (#270): the calls at their own speed, +1 WPM a right answer from 10 or 30 WPM up to 50,
 * while the user keys back with the keyer at the KEY Speed, which stays. The decoder is told the slower of the two
 * as a call starts and the KEY Speed as the answer is due (play, tick_cb): a call slower than the answer, heard at
 * the answer's speed, had its character gaps taken for word gaps, which end the trainer's own run (MorseText::own),
 * and the rest of the call was the answer; told the call's speed at 50 WPM the decoder, which reads no faster, lost
 * a dit of a call now and then and ended the run there too. At 10 WPM the calls up to 40 WPM (30 of them): faster
 * than four times the user's speed a dit of the call the decoder lost took the answer's first character with it */
static void tx_fixed(void) {
    printf("Calls with TX speed Fixed, the calls faster or slower than the answer (#270)\n");
    for (int tx : {10, 15, 25, 40}) {
        for (int from : {10, 30}) {
            if (tx == 10 && from == 30) continue;
            int rounds = 0, own = 0, into = 0, other = 0, lost = 0, stuck = 0, off = 0, top = 0;
            for (double delay : {30.0, 130.0, 250.0}) {
                Scenario sc = {"Calls, TX speed Fixed", from, delay, 0, 0, tx == 10 ? 30 : 40, 400, 1200};
                sc.tx_wpm   = tx;
                Result r    = learn(sc, 1);
                rounds += r.rounds;
                own += r.own_answers;
                into += r.into_answer;
                other += r.wrong - r.guard_lost;
                lost += r.guard_lost;
                stuck += !r.finished;
                off += std::fabs(r.wpm_end - tx) > 0.25f * tx;
                top = std::max(top, r.call_top);
            }
            check(own == 0 && into == 0 && other == 0 && stuck == 0 && off == 0,
                  "KEY Speed %d WPM, the calls from %d up to %d WPM: %d calls, our own character the answer %d "
                  "times, a call into the answer %d, answers wrong %d (and %d inside GUARD_MS), no answer heard %d, "
                  "the decoder's speed off the KEY Speed at the end %d", tx, from, top, rounds, own, into, other, lost,
                  stuck, off);
        }
    }
}

/* The X6200's base keying a message in CW (KEY Train or a transmission), heard by the decoder (not the trainer, Dec
 * SNR 8): the band's noise, then the base's own sidetone at the KEY Volume's level with the receiver's audio cut
 * (measured, cw_own_tone.h), through the codec's 16 bits, then the band again. dsp.cpp raises the decoder's audio
 * while the radio is in TX, which the radio thread sees late_ms after the audio changed. The decoder's text from
 * the key-down to 2.5 s after the key-up: the message's last character comes after its gap, then the band's noise
 * as characters (the app's squelch takes those, cw.cpp) */
struct OwnStart {
    int  band_wpm = 0;      /* the decoder's speed before (ElementTimer::expect), 0 its start */
    bool told     = false;  /* the key-down tells it the KEY Speed, 15 WPM (cw.cpp) */
};

static std::string own_keying(int key_vol, bool raise, double late_ms, OwnStart st = {}) {
    static const double BAND = 0.04, FLOOR = 3.5e-5;   /* the band's noise (~-47 dBFS at 700 Hz), the cut audio's */
    std::mt19937        rng(7);
    std::normal_distribution<double> gauss(0.0, 1.0);
    std::vector<Mark>   marks;
    double              dit = 1200.0 / 15, k = 3000.0;

    for (const char *c = "VVV TEST DE ON6URE"; *c; c++) {
        if (*c == ' ') {
            k += 4 * dit;   /* the word gap: 7 dots with the character's 3 */
            continue;
        }
        for (const char *p = morse_of(*c); *p; p++) {
            double el = *p == '.' ? dit : 3 * dit;
            marks.push_back({k, k + el});
            k += el + dit;
        }
        k += 2 * dit;
    }
    double      key_on = 3000.0 - 20.0, key_off = marks.back().off + 100.0;   /* QSK 100 ms */
    double      tone = pow(10.0, cw_own_tone_db(key_vol) / 20.0);
    float       gain = cw_own_tone_gain(key_vol);
    double      now  = 0;
    std::string text;
    cw::Receiver rx([&](const char *t, bool) {
                        if (now >= key_on && now <= key_off + 2500.0) text += t;
                    },
                    [](bool) {});
    cw::AudioResampler rs(RATE);

    rx.set_floor_db(8.0f);
    rx.set_band(TONE - 250.0, TONE + 250.0);
    if (st.band_wpm > 0) rx.expect(st.band_wpm);
    bool told = false;

    auto env = [&](double ms) {
        for (const Mark &m : marks) {
            if (ms < m.on || ms > m.off) continue;
            double x = 1.0;
            if (ms < m.on + EDGE) x = 0.5 - 0.5 * cos(M_PI * (ms - m.on) / EDGE);
            if (ms > m.off - EDGE) x = std::min(x, 0.5 - 0.5 * cos(M_PI * (m.off - ms) / EDGE));
            return x;
        }
        return 0.0;
    };
    std::vector<float> buf(FRAG);

    for (long n = 0; 1000.0 * n / RATE < key_off + 3000.0;) {
        for (int i = 0; i < FRAG; i++, n++) {
            double ms = 1000.0 * n / RATE;
            double x  = ms >= key_on && ms < key_off ? tone * env(ms) * sin(2.0 * M_PI * TONE * n / RATE) + FLOOR * gauss(rng)
                                                     : BAND * gauss(rng);
            x         = std::round(x * 32768.0) / 32768.0;   /* the codec's 16 bits */
            buf[i]    = raise && ms >= key_on && ms < key_off + late_ms ? cw_own_tone_apply((float)x, gain) : (float)x;
        }
        if (st.told && !told && now >= key_on) {
            rx.expect(15);
            told = true;
        }
        now = 1000.0 * n / RATE;
        rs.process(buf.size(), buf.data(), rx);
    }
    return text;
}

static void own_keying_x6200(void) {
    printf("The X6200's own keying, its sidetone at the KEY Volume's level (#198, #199)\n");
    for (int vol : {10, 30, 63}) {
        std::string t = own_keying(vol, false, 0);
        printf("        as it was, Volume %d: \"%s\"\n", vol, t.c_str());
    }
    check(own_keying(10, false, 0).find("TEST") == std::string::npos,
          "as it was, at Volume 10 (the default) the decoder does not read the message");
    for (int vol : {10, 20, 30, 40, 63}) {
        std::string t = own_keying(vol, true, 0);
        check(t.find("TEST DE ON6URE") != std::string::npos && t.find("VVV") != std::string::npos,
              "raised, Volume %d: \"%s\"", vol, t.c_str());
    }
    for (double late : {30.0, 80.0}) {
        std::string t = own_keying(10, true, late);
        check(t.find("VVV TEST DE ON6URE") != std::string::npos, "raised, Volume 10, TX seen %.0f ms after the key-up's "
              "audio (the band's noise raised that long, limited): \"%s\"", late, t.c_str());
    }
    for (int wpm : {46, 30, 10}) {
        std::string as = own_keying(10, true, 0, {wpm, false}), t = own_keying(10, true, 0, {wpm, true});
        printf("        the decoder at %d WPM before, not told: \"%s\"\n", wpm, as.c_str());
        /* Without a speed hint the first V can now be recovered. Check recovery by the next word here.
         * rx_timing_rules checks the first word itself with a clean detector input. */
        if (wpm == 46)
            check(as.find("TEST DE ON6URE") != std::string::npos,
                  "46 WPM before, no speed hint, recovered by the second word: \"%s\"", as.c_str());
        check(t.find("VVV TEST DE ON6URE") != std::string::npos, "raised, Volume 10, the decoder at %d WPM before, "
              "the key-down telling it the KEY Speed: \"%s\"", wpm, t.c_str());
    }
}

/* Practice on x6200_bb_fw (#763). A weak station on KEY Tone while idle (-78 dBFS RMS,
 * inside Xiegu's gate at Volume 10), then the paddle's A at 8 WPM (150 ms dots).
 * At Volume 10 the base sends -33.5 dB peak to the host DAC, at zero it sends nothing. */
static void practice_x6200(void) {
    for (int vol : {0, 10}) {
        std::string text;
        cw::Receiver rx([&](const char *t, bool) { text += t; }, [](bool) {});
        cw::AudioResampler rs(RATE);
        rx.set_floor_db(8.0f);
        rx.set_band(TONE - 250, TONE + 250);
        rx.trainer_range(true);
        rx.expect(8);   /* Practice, as soon as the user selects it */
        cw_own_gate_t gate;
        cw_own_gate_init(&gate, TONE, RATE);
        const auto levels = cw_own_levels(vol, true);
        std::vector<float> buf(FRAG);
        for (long n = 0; n < 9 * RATE;) {
            for (float &x : buf) {
                double ms = 1000.0 * n / RATE;
                double peak = ms >= 2000 && ms < 2180 ? 0.00018 : 0;
                if (vol && ((ms >= 4000 && ms < 4150) || (ms >= 4300 && ms < 4750))) peak = 0.0211;
                x = cw_own_gate(&gate, peak * sin(2 * M_PI * TONE * n++ / RATE), levels);
            }
            rs.process(buf.size(), buf.data(), rx);
            if (n < 4 * RATE && n + FRAG >= 4 * RATE)
                check(text.empty(), "Volume %d, no keying during a weak station on KEY Tone: \"%s\"", vol, text.c_str());
        }
        check(text == (vol ? "A " : ""), "Practice on the open X6200 base, Volume %d: \"%s\"", vol, text.c_str());
    }
}

static void learn_open_x6200(void) {
    for (int vol : {10, 40, 63}) {
        Scenario sc{"X6200 open base", 20, 80, 2, 1, 15, 600, 1400};
        sc.x6200     = 2;
        sc.open_base = true;
        sc.key_vol   = vol;
        sc.band_db   = vol == 10 ? -48 : -35;
        Result r = learn(sc, 11);
        check(r.finished && !r.wrong && !r.own_answers && !r.into_answer,
              "Learn on the open X6200 base, Volume %d, RX %.0f dBFS: %d of %d wrong",
              vol, sc.band_db, r.wrong, r.rounds);
    }
}

/* Learn on the X6200 (#718): the base back in receive after each character, the band's noise between them */
static void trainer_x6200(void) {
    printf("Learn on the X6200, the band's noise between the characters (#718)\n");
    auto run = [](int how, int wpm, int vol, double band, double over, double width, double delay,
                  double qsk = 100) {
        Scenario sc{"X6200", wpm, delay, 2, 1, 15, 600, 1400};

        sc.x6200   = how;
        sc.key_vol = vol;
        sc.band_db = band;
        sc.tone_db = over;
        sc.band_hz = width;
        sc.qsk     = qsk;
        return learn(sc, 11);
    };
    Result was = run(1, 13, 40, -42, 10, 500, 80);
    check(!was.finished || was.wrong > was.rounds / 2, "as it was, raised by the TX state: %d of %d wrong%s", was.wrong,
          was.rounds, was.finished ? "" : ", then nothing heard");
    static const struct {
        int    wpm, vol;
        double band, over, width, delay;
    } t[] = {
        {13, 40, -42, 10, 500, 80},  {20, 40, -42, 10, 500, 80},  {30, 40, -42, 10, 500, 30},  {10, 40, -42, 10, 500, 150},
        {13, 10, -42, 0, 500, 80},   {13, 10, -90, 0, 500, 80},   {20, 63, -42, 10, 500, 80},  {20, 63, -42, 0, 500, 80},
        {13, 40, -60, 10, 500, 80},  {13, 40, -75, 0, 500, 80},   {13, 63, -60, 10, 500, 80},  {13, 40, -42, 10, 2400, 80},
        {13, 40, -42, 10, 250, 80},  {13, 40, -60, 10, 250, 80},  {13, 10, -100, 0, 500, 80}, {13, 10, -94, 0, 500, 80},  {13, 10, -30, 0, 500, 80}, {25, 10, -42, 0, 500, 80},
        {30, 10, -42, 0, 500, 80},   {20, 15, -80, 0, 500, 80},  {20, 25, -20, 5, 500, 80},   {40, 40, -42, 10, 500, 80},
    };
    for (const auto &c : t) {
        Result r = run(2, c.wpm, c.vol, c.band, c.over, c.width, c.delay);
        check(r.finished && r.wrong == 0 && r.own_answers == 0, "%d WPM, Volume %d (sidetone %.0f dBFS), band %.0f dBFS, "
              "%.0f Hz wide: %d of %d wrong", c.wpm, c.vol, cw_own_tone_db(c.vol) + c.over, c.band, c.width, r.wrong, r.rounds);
    }
    /* Short QSK times: the band comes back between the dits and dahs of a character too */
    for (double qsk : {5.0, 40.0})
        for (int wpm : {13, 25})
            for (int vol : {10, 40}) {
                Result r = run(2, wpm, vol, -42, 0, 500, 80, qsk);
                check(r.finished && r.wrong == 0 && r.own_answers == 0, "QSK time %.0f ms, %d WPM, Volume %d: %d of %d wrong",
                      qsk, wpm, vol, r.wrong, r.rounds);
            }
}

/* No samples. At 50 WPM even an E and its gap fit between two turns of the trainer's timer.
 * Start just before the millisecond clock wraps. */
static void key_line(void) {
    static std::string text;
    auto give = [](const char *s) { text += s; };
    for (int wpm : {5, 13, 20, 50}) {
        for (double ratio : {2.5, 3.0, 4.5}) {
            double dot = 1200.0 / wpm;
            uint32_t now = UINT32_MAX - 100;
            text.clear();
            cwt_key_reset(true);
            cwt_key_edge(false, now, wpm);
            check(!cwt_key_used(), "a stray key-up leaves the KEY jack in use");
            for (const char *p = "-. -.-- --... -..-  . - ..--.."; *p; ++p) {
                if (*p == ' ') {
                    now += (uint32_t)((p[1] == ' ' ? 4 : 2) * dot);
                    continue;
                }
                cwt_key_edge(true, now, wpm);
                now += (uint32_t)((*p == '-' ? ratio : 1) * dot);
                cwt_key_edge(false, now, wpm);
                now += (uint32_t)dot;
            }
            cwt_key_poll(now + (uint32_t)(2 * dot), give);
            check(cwt_key_used() && text == "NY7X ET?", "key line at %d WPM, Ratio %.1f: \"%s\"", wpm, ratio, text.c_str());
            cwt_key_poll(now + 2000, give);
            cwt_key_poll(now + 3000, give);
            check(text == "NY7X ET? ", "the last space only once");
        }
    }

    text.clear();
    cwt_key_reset(true);
    cwt_key_edge(true, 0, 20);
    cwt_key_edge(false, 60, 20);
    cwt_key_poll(59, give);     /* tick read before the release */
    cwt_key_edge(true, 120, 20);
    cwt_key_edge(false, 300, 20);
    cwt_key_poll(410, give);
    check(text == "A", "a quick answer before the audio guard expires: \"%s\"", text.c_str());
    cwt_key_edge(true, 500, 20);
    cwt_key_reset(false);
    cwt_key_edge(false, 680, 20);
    cwt_key_edge(true, 740, 20);
    cwt_key_edge(false, 800, 20);
    cwt_key_poll(2000, give);
    check(text == "A" && !cwt_key_used(), "stopping drops the partial answer and ignores later keying");
}

int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    key_line();
    morse_text_rules();
    table_rules();
    element_timer_rules();
    rx_timing_rules();
    answer_rules();
    end_to_end();
    trainer_x6200();
    practice_x6200();
    learn_open_x6200();
    no_character();
    call_pauses();
    first_groups();
    tx_fixed();
    own_keying_x6200();
    printf("%d of %d CW trainer cases as they should be\n", good, cases);
    return good == cases ? 0 : 1;
}
