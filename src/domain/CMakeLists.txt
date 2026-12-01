add_library(palletizing_domain models.cpp rpc_policy.cpp)
set_target_properties(palletizing_domain PROPERTIES AUTOMOC OFF)
target_include_directories(palletizing_domain PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
