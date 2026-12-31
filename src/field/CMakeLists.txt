add_library(FIELD STATIC contests.c refs.c flog.c hunter.c rbn.c bands.c qsy.c)
target_link_libraries(FIELD PUBLIC CLUSTER m)
