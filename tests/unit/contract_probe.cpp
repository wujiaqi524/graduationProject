#include "palletizing/v1/management.grpc.pb.h"
#include "palletizing/v1/robot.grpc.pb.h"
#include <grpcpp/grpcpp.h>
#include <chrono>
#include <iostream>
int main(int argc,char** argv) {
    if(argc!=2) return 2;
    auto channel=grpc::CreateChannel(argv[1],grpc::InsecureChannelCredentials());
    auto robots=palletizing::v1::RobotService::NewStub(channel);
    auto tasks=palletizing::v1::TaskService::NewStub(channel);
    grpc::ClientContext rctx,tctx;
    const auto deadline=std::chrono::system_clock::now()+std::chrono::seconds(2);
    rctx.set_deadline(deadline); tctx.set_deadline(deadline);
    palletizing::v1::ListRobotsRequest listRequest; palletizing::v1::ListRobotsResponse listReply;
    palletizing::v1::CreateTaskRequest createRequest; palletizing::v1::CreateTaskResponse createReply;
    auto r=robots->ListRobots(&rctx,listRequest,&listReply);
    auto t=tasks->CreateTask(&tctx,createRequest,&createReply);
    if(r.error_code()!=grpc::StatusCode::UNIMPLEMENTED || t.error_code()!=grpc::StatusCode::UNIMPLEMENTED) return 1;
    std::cout<<"CONTRACT_UNIMPLEMENTED_CONFIRMED"<<std::endl; return 0;
}
