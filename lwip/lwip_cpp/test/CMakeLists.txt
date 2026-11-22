add_executable(lwip.lwip_cpp_test)
emil_build_for(lwip.lwip_cpp_test BOOL EMIL_BUILD_TESTS)
emil_add_test(lwip.lwip_cpp_test)

target_sources(lwip.lwip_cpp_test PRIVATE
    TestConnectionLwIp.cpp
)

target_link_libraries(lwip.lwip_cpp_test PRIVATE
    gmock_main
    infra.timer_test_helper
    lwip.lwip_cpp
    services.network_test_doubles
    services.tracer
)
