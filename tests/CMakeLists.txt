find_package(Qt6 6.4 REQUIRED COMPONENTS Test)
add_executable(sqlite_probe unit/sqlite_probe.cpp)
target_link_libraries(sqlite_probe PRIVATE palletizing_common)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME sqlite_process_reopen COMMAND "${Python3_EXECUTABLE}"
  "${CMAKE_CURRENT_SOURCE_DIR}/integration/sqlite_reopen.py" $<TARGET_FILE:sqlite_probe>)
if(BUILD_SERVER)
  add_test(NAME server_invalid_endpoint COMMAND palletizing_server --listen 0.0.0.0:50051)
  set_tests_properties(server_invalid_endpoint PROPERTIES WILL_FAIL TRUE)
endif()
if(BUILD_CLIENT)
  add_executable(chart_test unit/chart_test.cpp)
  target_link_libraries(chart_test PRIVATE Qt6::Test palletizing_client_ui)
  add_test(NAME chart_render COMMAND chart_test)
  set_tests_properties(chart_render PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
if(BUILD_CLIENT AND BUILD_SERVER)
  add_test(NAME rpc_and_client_smoke COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/integration/rpc_smoke.py"
    $<TARGET_FILE:palletizing_server> $<TARGET_FILE:capabilities_probe> $<TARGET_FILE:palletizing_client>
    "${CMAKE_BINARY_DIR}/evidence")
  set_tests_properties(rpc_and_client_smoke PROPERTIES TIMEOUT 35 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
set_tests_properties(sqlite_process_reopen PROPERTIES TIMEOUT 15)
