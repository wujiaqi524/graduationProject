#pragma once
#include "server/auth_manager.h"
namespace palletizing {
class RecipeCatalog {
public:
    explicit RecipeCatalog(AuthManager& auth):auth_(auth){}
    AuthResult list(const RpcIdentity&,const v1::ListRecipesRequest&);
    AuthResult get(const RpcIdentity&,const v1::GetRecipeRequest&);
    AuthResult save(const RpcIdentity&,const v1::SaveRecipeRequest&);
    AuthResult archive(const RpcIdentity&,const v1::ArchiveRecipeRequest&);
    // Called inside the future task-create transaction; returns a detached immutable value.
    static AuthResult snapshotForTask(QSqlDatabase&,const std::string& id,quint64 version);
private:
    AuthManager& auth_;
};
QString encodeRecipeSnapshot(const v1::RecipeVersion&);
bool decodeRecipeSnapshot(const QString&,v1::RecipeVersion*);
bool validRecipeParameters(const v1::RecipeParameters&);
}
