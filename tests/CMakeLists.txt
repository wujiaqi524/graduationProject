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
    "${CMAKE_BINARY_DIR}/evidence" $<TARGET_FILE:contract_probe>)
  set_tests_properties(rpc_and_client_smoke PROPERTIES TIMEOUT 35 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
set_tests_properties(sqlite_process_reopen PROPERTIES TIMEOUT 15)

add_executable(domain_test unit/domain_test.cpp)
target_link_libraries(domain_test PRIVATE palletizing_domain Qt6::Test)
add_test(NAME domain_rules COMMAND domain_test)

add_executable(migration_test unit/migration_test.cpp)
target_link_libraries(migration_test PRIVATE palletizing_common Qt6::Test)
add_test(NAME database_migrations COMMAND migration_test)
add_executable(migration_probe unit/migration_probe.cpp)
target_link_libraries(migration_probe PRIVATE palletizing_common)
add_test(NAME concurrent_migration_processes COMMAND "${Python3_EXECUTABLE}"
  "${CMAKE_CURRENT_SOURCE_DIR}/integration/migration_process.py" $<TARGET_FILE:migration_probe>)
set_tests_properties(concurrent_migration_processes PROPERTIES TIMEOUT 20)

add_executable(protocol_test unit/protocol_test.cpp)
target_link_libraries(protocol_test PRIVATE palletizing_proto palletizing_domain Qt6::Test)
add_test(NAME protocol_contract COMMAND protocol_test)
add_executable(contract_probe unit/contract_probe.cpp)
target_link_libraries(contract_probe PRIVATE palletizing_proto)

add_executable(consistency_test unit/consistency_test.cpp)
target_link_libraries(consistency_test PRIVATE palletizing_protocol_rules Qt6::Test)
add_test(NAME idempotency_policy_rules COMMAND consistency_test)

if(BUILD_SERVER)
  add_executable(server_runtime_test unit/server_runtime_test.cpp)
  target_link_libraries(server_runtime_test PRIVATE palletizing_server_runtime Qt6::Test)
  add_test(NAME server_runtime_unit COMMAND server_runtime_test)
  add_test(NAME server_runtime_process COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/integration/server_runtime.py"
    $<TARGET_FILE:palletizing_server> $<TARGET_FILE:capabilities_probe> "${CMAKE_BINARY_DIR}/evidence")
  set_tests_properties(server_runtime_unit server_runtime_process PROPERTIES TIMEOUT 35)
endif()

if(BUILD_SERVER)
  add_executable(auth_test unit/auth_test.cpp)
  target_link_libraries(auth_test PRIVATE palletizing_auth Qt6::Test)
  add_test(NAME authentication_unit COMMAND auth_test)
  set_tests_properties(authentication_unit PROPERTIES TIMEOUT 60)
endif()
if(BUILD_SERVER)
  add_executable(auth_rpc_probe integration/auth_rpc_probe.cpp)
  target_link_libraries(auth_rpc_probe PRIVATE palletizing_proto Qt6::Core)
  add_test(NAME authentication_rpc_process COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/integration/auth_process.py" $<TARGET_FILE:palletizing_server>
    $<TARGET_FILE:auth_rpc_probe> "${CMAKE_BINARY_DIR}/evidence")
  set_tests_properties(authentication_rpc_process PROPERTIES TIMEOUT 100)
endif()
if(BUILD_SERVER)
  add_executable(robot_catalog_test unit/robot_catalog_test.cpp)
  target_link_libraries(robot_catalog_test PRIVATE palletizing_service Qt6::Test)
  add_test(NAME robot_catalog_unit COMMAND robot_catalog_test)
  set_tests_properties(robot_catalog_unit PROPERTIES TIMEOUT 60)
endif()
if(BUILD_SERVER)
  add_executable(robot_rpc_probe integration/robot_rpc_probe.cpp)
  target_link_libraries(robot_rpc_probe PRIVATE palletizing_proto Qt6::Core)
  add_test(NAME robot_registry_rpc_process COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/integration/robot_process.py" $<TARGET_FILE:palletizing_server>
    $<TARGET_FILE:robot_rpc_probe> $<TARGET_FILE:capabilities_probe> "${CMAKE_BINARY_DIR}/evidence")
  set_tests_properties(robot_registry_rpc_process PROPERTIES TIMEOUT 150)
endif()
