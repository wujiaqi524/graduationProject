add_executable(capabilities_probe capabilities_probe.cpp)
target_link_libraries(capabilities_probe PRIVATE palletizing_proto Qt6::Core)
install(TARGETS capabilities_probe RUNTIME DESTINATION bin)
