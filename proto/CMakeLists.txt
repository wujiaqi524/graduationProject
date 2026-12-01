set(PROTO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")
set(GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${GENERATED_DIR}/palletizing/v1")
set(PROTO_SOURCES)
set(PROTO_FILES)
foreach(name types robot management)
  list(APPEND PROTO_FILES "${PROTO_ROOT}/palletizing/v1/${name}.proto")
endforeach()
foreach(name types robot management)
  set(BASE "${GENERATED_DIR}/palletizing/v1/${name}")
  add_custom_command(OUTPUT "${BASE}.pb.cc" "${BASE}.pb.h" "${BASE}.grpc.pb.cc" "${BASE}.grpc.pb.h"
    COMMAND protobuf::protoc --proto_path=${PROTO_ROOT} --cpp_out=${GENERATED_DIR}
      --grpc_out=${GENERATED_DIR} --plugin=protoc-gen-grpc=$<TARGET_FILE:gRPC::grpc_cpp_plugin>
      "${PROTO_ROOT}/palletizing/v1/${name}.proto"
    DEPENDS ${PROTO_FILES} protobuf::protoc gRPC::grpc_cpp_plugin VERBATIM)
  list(APPEND PROTO_SOURCES "${BASE}.pb.cc" "${BASE}.grpc.pb.cc")
endforeach()
add_library(palletizing_proto ${PROTO_SOURCES})
set_target_properties(palletizing_proto PROPERTIES AUTOMOC OFF)
target_include_directories(palletizing_proto PUBLIC "${GENERATED_DIR}")
target_link_libraries(palletizing_proto PUBLIC protobuf::libprotobuf gRPC::grpc++)
