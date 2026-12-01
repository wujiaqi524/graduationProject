add_library(palletizing_client_ui monitor_window.cpp)
target_link_libraries(palletizing_client_ui PUBLIC palletizing_proto palletizing_common
  Qt6::Widgets Qt6::Charts Qt6::Concurrent)
add_executable(palletizing_client main.cpp)
target_link_libraries(palletizing_client PRIVATE palletizing_client_ui)
install(TARGETS palletizing_client RUNTIME DESTINATION bin)
