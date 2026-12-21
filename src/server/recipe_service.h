#pragma once
#include "server/recipe_catalog.h"
#include "palletizing/v1/management.grpc.pb.h"
namespace palletizing {
class RecipeService final:public v1::RecipeService::Service {
public:
    explicit RecipeService(RecipeCatalog& catalog):catalog_(catalog){}
    grpc::Status ListRecipes(grpc::ServerContext*,const v1::ListRecipesRequest*,v1::ListRecipesResponse*) override;
    grpc::Status GetRecipe(grpc::ServerContext*,const v1::GetRecipeRequest*,v1::RecipeVersion*) override;
    grpc::Status SaveRecipe(grpc::ServerContext*,const v1::SaveRecipeRequest*,v1::SaveRecipeResponse*) override;
    grpc::Status ArchiveRecipe(grpc::ServerContext*,const v1::ArchiveRecipeRequest*,v1::MutationResult*) override;
private:RecipeCatalog& catalog_;
};
}
