#include "server/recipe_service.h"
namespace palletizing {
namespace {
template<class Reply,class Callback>
grpc::Status invoke(grpc::ServerContext* context,Reply* reply,Callback callback,const std::string& id={}){
    const AuthResult unexpected{grpc::StatusCode::INTERNAL,v1::BUSINESS_CODE_STORAGE_FAILURE,"Recipe operation unavailable",{},{},0};
    try{RpcIdentity identity;const auto parsed=identityFromContext(context,&identity);if(!parsed.ok())return finishAuth(context,parsed);
        const auto result=callback(identity);if(!result.ok())return finishAuth(context,result,id);
        if(!reply->ParseFromArray(result.payload.constData(),int(result.payload.size())))return finishAuth(context,unexpected);
        return grpc::Status::OK;
    }catch(...){return finishAuth(context,unexpected);}
}
}
grpc::Status RecipeService::ListRecipes(grpc::ServerContext* c,const v1::ListRecipesRequest* q,v1::ListRecipesResponse* r){return invoke(c,r,[&](const RpcIdentity& id){return catalog_.list(id,*q);});}
grpc::Status RecipeService::GetRecipe(grpc::ServerContext* c,const v1::GetRecipeRequest* q,v1::RecipeVersion* r){return invoke(c,r,[&](const RpcIdentity& id){return catalog_.get(id,*q);});}
grpc::Status RecipeService::SaveRecipe(grpc::ServerContext* c,const v1::SaveRecipeRequest* q,v1::SaveRecipeResponse* r){return invoke(c,r,[&](const RpcIdentity& id){return catalog_.save(id,*q);},q->context().request_id());}
grpc::Status RecipeService::ArchiveRecipe(grpc::ServerContext* c,const v1::ArchiveRecipeRequest* q,v1::MutationResult* r){return invoke(c,r,[&](const RpcIdentity& id){return catalog_.archive(id,*q);},q->context().request_id());}
}
