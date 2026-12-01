add_library(palletizing_common sqlite_store.cpp)
target_include_directories(palletizing_common PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(palletizing_common PUBLIC Qt6::Core Qt6::Sql)
