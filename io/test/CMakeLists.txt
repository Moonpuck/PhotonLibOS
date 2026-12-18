# signalfd and fork are Linux-only kernel features. Skip these tests on
# macOS and Windows.
if (LINUX)
    photon_add_test(signalfdtest signalfdtest.cpp)
    photon_add_test(signalfdboom signalfdboom.cpp)
    photon_add_test(test-fork test-fork.cpp
        DEFS $<$<BOOL:${PHOTON_ENABLE_URING}>:PHOTON_URING=on>)
endif ()

# test-syncio (POSIX AIO) and test-iouring are Linux-only. Skip on macOS
# (no libaio, no io_uring) and Windows (neither).
if (LINUX)
    photon_add_test(test-syncio test-syncio.cpp)
    # test-iouring exercises the io_uring event engine, which only exists when
    # the uring module is built; without PHOTON_ENABLE_URING photon::init()
    # has no engine to install and every event_engine fixture fails.
    if (PHOTON_ENABLE_URING)
        photon_add_test(test-iouring test-iouring.cpp)
        target_link_libraries(test-iouring PRIVATE Photon::uring)
        target_compile_definitions(test-iouring PRIVATE PHOTON_URING=on)
    endif ()
    photon_add_test(test-iouring-uaf test-iouring-uaf.cpp)
endif ()

if (PHOTON_ENABLE_SPDK)
    photon_add_test(test-spdkbdev test-spdkbdev.cpp)
    photon_add_test(test-spdknvme test-spdknvme.cpp)
endif()
