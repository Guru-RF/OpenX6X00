#pragma once

typedef enum {
    // "CQ CALL ..." or "CQ DX CALL ..." or "CQ EU CALL ..."
    FTX_MSG_TYPE_CQ,
    // "CALL1 CALL2 GRID"
    FTX_MSG_TYPE_GRID,
    // "CALL1 CALL2 +1"
    FTX_MSG_TYPE_REPORT,
    // "CALL1 CALL2 R+1"
    FTX_MSG_TYPE_R_REPORT,
    // "CALL1 CALL2 RR73"
    FTX_MSG_TYPE_RR73,
    // "CALL1 CALL2 73"
    FTX_MSG_TYPE_73,

    FXT_MSG_TYPE_OTHER,
} ftx_msg_type_t;

typedef struct {
    char           grid[9];
    char           call_de[13];
    int            local_snr;
    int            remote_snr;
    bool           to_me;
    float          freq_hz;
    float          time_sec;
    ftx_msg_type_t type;
    /* A CB station's free text to us, "1AT106 -07" (WSJT-CB sends its reports, RR73 and 73 to another CB call so):
     * call_de is the station of the QSO it was taken for, not a call the message names. No spot of it */
    bool           free_text;
} ftx_msg_meta_t;

typedef struct {
    char msg[35];
    int  repeats;
} ftx_tx_msg_t;

/* Keep the TX settings with our signal report, including while its QSO is aside. */
typedef struct {
    int   freq_hz;
    float watts;
} ftx_tx_settings_t;

/* aside: a QSO the sequence had put aside (another one is current), ended late by its station; in
 * Hound mode also one from before Hound on that its station took up again (Hound's is in progress) */
typedef void (*save_qso_cb_t)(const char *remote_callsign, const char *remote_grid, const int r_snr, const int s_snr,
                              bool aside, ftx_tx_settings_t tx);
typedef bool (*is_pota_cb_t)(const char *callsign);

#ifdef __cplusplus
#include <string>
#include <vector>

std::vector<std::string> split_text(std::string text);

class Candidate {
  public:
    Candidate(std::string remote_callsign);
    void set_grid(std::string grid);
    void set_report(int report);
    void set_msg_type(ftx_msg_type_t msg_type, float freq_hz = 0.0f);
    void set_local_snr(int snr);
    void set_rcvd_snr(int snr);
    bool match_callsign(std::string callsign);
    bool heard_near(float freq_hz);
    const std::string &callsign() const;
    bool signing_off();
    bool is_over();
    bool can_be_saved();
    bool is_saved();
    bool sent_report();
    void sending(std::string text);
    void sent(std::string text, ftx_tx_settings_t tx);
    void not_sent();
    bool quiet_slot(int max_repeats);
    void set_aside();
    bool aside_slot();
    void save_qso(save_qso_cb_t save_qso_cb, bool aside = false);

    std::string get_tx_text(std::string local_callsign, std::string local_qth, bool local_std = true,
                            bool cb_pair = false);

  private:
    std::string    _remote_callsign;
    int            _local_snr;
    ftx_msg_type_t _last_rx_type;
    std::string    _grid;
    int            _rcvd_snr;
    int            _sent_snr;
    bool           _saved=false;
    bool           _ended=false;    /* logged, and not begun again since (a call, a grid or a report) */
    int            _quiet_slots=0;  /* slots since its last message (put aside: since then too) */
    std::string    _report_text;    /* our report (or R-report) as made last */
    bool           _report_out=false;   /* a report of ours went out */
    bool           _report_airing=false; /* it is on the air now */
    ftx_tx_settings_t _tx{};
    int            _out_snr;        /* the report in it, the one logged: one made since may never go */
    float          _freq_hz=0.0f;   /* the audio frequency its station was last heard on, 0 not known */
};

class FTxQsoProcessor {
  public:
    FTxQsoProcessor(std::string local_callsign, std::string local_qth, save_qso_cb_t save_qso_cb, int max_repeats=-1);
    ~FTxQsoProcessor();

    /// @brief Pass an RXed text, update internal state and meta
    /// @param[in] text received text
    /// @param[in] snr local snr value
    /// @param[out] meta meta information to fill
    /// @param[out] tx_msg TX message to fill
    void add_rx_text(std::string text, const int snr, ftx_msg_meta_t *meta, ftx_tx_msg_t *tx_msg);

    void process_grid(ftx_msg_meta_t *meta, std::vector<std::string> &tokens, const int snr, ftx_tx_msg_t &tx_msg);
    void process_report(ftx_msg_meta_t *meta, std::vector<std::string> &tokens, const int snr, ftx_tx_msg_t &tx_msg);
    void process_r_report(ftx_msg_meta_t *meta, std::vector<std::string> &tokens, const int snr, ftx_tx_msg_t &tx_msg);
    void process_rr73(ftx_msg_meta_t *meta, std::vector<std::string> &tokens, const int snr, ftx_tx_msg_t &tx_msg);
    void process_73(ftx_msg_meta_t *meta, std::vector<std::string> &tokens, const int snr, ftx_tx_msg_t &tx_msg);
    void process_cq(ftx_msg_meta_t *meta, std::vector<std::string> &tokens, const int snr);

    void set_auto(bool);
    /// @brief Our call is a standard one (the default): false for one like KF0QGT/6Y, PA/ON6URE, which answers as
    /// WSJT-X does, "<W1ABC> KF0QGT/6Y" to a CQ and "<W1ABC> KF0QGT/6Y RR73|73" (type 4, our call in plain text).
    /// A CB call of ours (26AT101) is one too; with another CB call the QSO goes as WSJT-CB makes it (cb_pair)
    void set_local_standard(bool);
    void set_max_repeats(int);
    void set_is_pota(is_pota_cb_t);
    void set_hound(bool on);
    /// @brief A message of ours is keyed: a QSO whose report it is stays, also when the operator moves on meanwhile.
    /// One of sent() and not_sent() follows
    void sending(std::string text);
    void sent(std::string text, ftx_tx_settings_t tx);
    void not_sent();
    void start_new_slot();
    void reset();
    void clear();
    void start_qso(const ftx_msg_meta_t *meta, ftx_tx_msg_t *tx_msg);
    bool can_call(const char *call);
    bool start_call(const char *call, ftx_tx_msg_t *tx_msg);

    bool can_save_qso();
    bool force_save_qso();
    bool has_current();
    bool ready_for_cq();
    const char *exchange_call();

  private:
    bool          _auto    = true;
    bool          _have_tx = false;
    bool          _local_std = true;
    std::string   _local_callsign;
    std::string   _local_qth;
    save_qso_cb_t _save_qso_cb;
    int           _max_repeats = -1;
    is_pota_cb_t  _is_pota = NULL;
    bool          _cur_fresh = false;   /* the current QSO is a non-POTA caller of this slot, not answered yet */
    std::string   _gave_way;            /* the logged QSO a caller took over in this slot: back if its station sends */
    bool          _hound = false;       /* Hound mode: our messages are Hound's, not the sequence's */

    ftx_msg_type_t _last_rx_type;
    Candidate     *_next_candidate = NULL;
    Candidate     *_cur_candidate  = NULL;
    /* QSOs no longer current whose station may still end them (or did, logged): one per station,
     * the oldest first */
    std::vector<Candidate *> _aside;

    Candidate **get_candidate_to_update(std::string call_de);
    bool        cb_pair(std::string call);
    Candidate  *cb_sender(float freq_hz);
    std::string answer(Candidate *candidate);
    Candidate  *get_or_create_cur_candidate(std::string remote_callsign);
    void        save_current();
    void        put_aside(Candidate *candidate);
    Candidate  *find_aside(std::string call);
    Candidate  *take_aside(std::string call);
    Candidate  *candidate_for(std::string call);
    void        take_over(std::string call);
    bool        take_back(std::string call);
    bool        take_up(std::string call);
    bool        take_ahead(std::string call);
};
#else
typedef struct FTxQsoProcessor FTxQsoProcessor;
#endif

#ifdef __cplusplus
extern "C" {
#endif

extern FTxQsoProcessor *ftx_qso_processor_init(const char *local_callsign, const char *qth, save_qso_cb_t save_qso_cb, int max_repeats);
extern void             ftx_qso_processor_delete(FTxQsoProcessor *p);
extern void ftx_qso_processor_add_rx_text(FTxQsoProcessor *p, const char *text, const int snr, ftx_msg_meta_t *meta,
                                          ftx_tx_msg_t *tx_msg);
extern void ftx_qso_processor_set_auto(FTxQsoProcessor *p, bool);
/* Our call is standard (msg_encode.h ftx_call_is_standard): true by default */
extern void ftx_qso_processor_set_local_standard(FTxQsoProcessor *p, bool);
extern void ftx_qso_processor_set_max_repeats(FTxQsoProcessor *p, int max_repeats);
extern void ftx_qso_processor_set_is_pota(FTxQsoProcessor *p, is_pota_cb_t is_pota);
/* A message of ours goes out (transmit()): a QSO is kept aside only once its report went out */
extern void ftx_qso_processor_sending(FTxQsoProcessor *p, const char *text);
extern void ftx_qso_processor_sent(FTxQsoProcessor *p, const char *text, ftx_tx_settings_t tx);
extern void ftx_qso_processor_not_sent(FTxQsoProcessor *p);
extern void ftx_qso_processor_start_new_slot(FTxQsoProcessor *p);
/* No current QSO: put aside, its station's late message still logs it (TX CQ) */
extern void ftx_qso_processor_reset(FTxQsoProcessor *p);
/* Hound on or off: no current QSO, the ones put aside still logged at their late message */
extern void ftx_qso_processor_set_hound(FTxQsoProcessor *p, bool on);
extern void ftx_qso_processor_start_qso(FTxQsoProcessor *p, const ftx_msg_meta_t *meta, ftx_tx_msg_t *tx_msg);
/* Can we encode an opening message to this other station? Leaves the sequence alone. */
extern bool ftx_qso_processor_can_call(FTxQsoProcessor *p, const char *call);
/* Call a station without a decode. On failure the current QSO and queued message are unchanged. */
extern bool ftx_qso_processor_start_call(FTxQsoProcessor *p, const char *call, ftx_tx_msg_t *tx_msg);

extern bool ftx_qso_processor_can_save_qso(FTxQsoProcessor *p);
extern bool ftx_qso_processor_force_save_qso(FTxQsoProcessor *p);
extern bool ftx_qso_processor_has_current(FTxQsoProcessor *p);
/* No exchange in progress, or a logged one past its sign-off slot. */
extern bool ftx_qso_processor_ready_for_cq(FTxQsoProcessor *p);

/* The station selected for an exchange, NULL for no station or a sign-off (including a repeat).
 * Borrowed until the next processor step. */
extern const char *ftx_qso_processor_exchange_call(FTxQsoProcessor *p);

#ifdef __cplusplus
}
#endif
