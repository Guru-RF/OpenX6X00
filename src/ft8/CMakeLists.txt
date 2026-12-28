add_library(FT8 STATIC
    auto_answer.cpp qso.cpp worker.c utils.c gfsk.c
    decode_list.c heard.c row_look.c
    cq_scheduler.c msg_encode.c
    tx_worker.c
    audio_worker.c slot_diag.c
    hound.c
    time_sync.c
)

include_directories("${CMAKE_CURRENT_SOURCE_DIR}/..")
include_directories("${CMAKE_CURRENT_SOURCE_DIR}/../qth")

# Nothing in it uses the radio: no control library (it was linked here until the hw split)
