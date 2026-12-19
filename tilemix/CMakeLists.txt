# x6100-tilemix: the map tiles' pictures for x6100-maps (see tilemix.c). On the PC too, for tools/maps' test
find_package(PNG REQUIRED)
find_package(JPEG REQUIRED)
add_executable(x6100-tilemix tilemix.c)
target_link_libraries(x6100-tilemix PRIVATE PNG::PNG JPEG::JPEG)
install(TARGETS x6100-tilemix DESTINATION sbin)
