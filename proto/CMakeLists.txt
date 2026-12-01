set(PROTO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")
set(PROTO_FILE "${PROTO_ROOT}/palletizing/v1/robot.proto")
set(GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${GENERATED_DIR}/palletizing/v1")
set(GENERATED_BASE "${GENERATED_DIR}/palletizing/v1/robot")
add_custom_command(OUTPUT "${GENERATED_BASE}.pb.cc" "${GENERATED_BASE}.pb.h"
    "${GENERATED_BASE}.grpc.pb.cc" "${GENERATED_BASE}.grpc.pb.h"
  COMMAND protobuf::protoc --proto_path=${PROTO_ROOT} --cpp_out=${GENERATED_DIR}
    --grpc_out=${GENERATED_DIR} --plugin=protoc-gen-grpc=$<TARGET_FILE:gRPC::grpc_cpp_plugin>
    "${PROTO_FILE}"
  DEPENDS "${PROTO_FILE}" protobuf::protoc gRPC::grpc_cpp_plugin VERBATIM)
add_library(palletizing_proto "${GENERATED_BASE}.pb.cc" "${GENERATED_BASE}.grpc.pb.cc")
set_target_properties(palletizing_proto PROPERTIES AUTOMOC OFF)
target_include_directories(palletizing_proto PUBLIC "${GENERATED_DIR}")
target_link_libraries(palletizing_proto PUBLIC protobuf::libprotobuf gRPC::grpc++)
