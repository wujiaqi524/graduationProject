#include "server/recipe_catalog.h"
#include "server/robot_configuration.h"
#include "server/sql_helpers.h"
#include "domain/models.h"
#include <google/protobuf/util/json_util.h>
#include <QUuid>
#include <limits>
namespace palletizing {
namespace {
using Code=grpc::StatusCode;
constexpr auto saveMethod="/palletizing.v1.RecipeService/SaveRecipe";
constexpr auto archiveMethod="/palletizing.v1.RecipeService/ArchiveRecipe";
const QString columns="r.recipe_id,r.name,r.archived,r.version,v.version,v.box_length_mm,v.box_width_mm,v.box_height_mm,v.pallet_length_mm,v.pallet_width_mm,v.boxes_per_layer,v.default_layers,v.max_height_mm,v.cycle_ms,v.rotate_boxes,v.created_at_ms";
const QString joined=" FROM recipes r JOIN recipe_versions v ON r.recipe_id=v.recipe_id ";
AuthResult failure(Code code,v1::BusinessCode business,const char* message,const QString& id={},quint64 version=0) {return {code,business,message,{},id.toStdString(),version};}
AuthResult successful(const google::protobuf::MessageLite& message) {return {Code::OK,v1::BUSINESS_CODE_OK,{},QByteArray::fromStdString(message.SerializeAsString()),{},0};}
bool validId(const std::string& id) {return !id.empty()&&validRobotId(QString::fromStdString(id));}
void integer(QByteArray& out,quint64 value){for(int n=7;n>=0;--n)out.append(char((value>>(8*n))&255));}
void frame(QByteArray& out,const std::string& value){integer(out,value.size());out.append(value.data(),qsizetype(value.size()));}
v1::RecipeVersion row(QSqlQuery& q){
    v1::RecipeVersion result;result.set_recipe_id(q.value(0).toString().toStdString());result.set_name(q.value(1).toString().toStdString());result.set_archived(q.value(2).toBool());
    result.set_metadata_version(q.value(3).toULongLong());result.set_version(q.value(4).toULongLong());auto* p=result.mutable_parameters();
    p->set_box_length_mm(q.value(5).toInt());p->set_box_width_mm(q.value(6).toInt());p->set_box_height_mm(q.value(7).toInt());p->set_pallet_length_mm(q.value(8).toInt());p->set_pallet_width_mm(q.value(9).toInt());
    p->set_boxes_per_layer(q.value(10).toUInt());p->set_default_layers(q.value(11).toUInt());p->set_max_height_mm(q.value(12).toInt());p->set_cycle_ms(q.value(13).toUInt());p->set_rotate_boxes(q.value(14).toBool());result.set_created_at_utc_ms(q.value(15).toLongLong());
    if(!validRecipeParameters(*p))throw DatabaseFailure{};
    return result;
}
qint64 revision(QSqlDatabase& db){
    auto q=checkedQuery(db,"SELECT value FROM bootstrap_settings WHERE key='recipes_revision'");if(!q.next())return 0;
    bool ok=false;const auto value=q.value(0).toString().toLongLong(&ok);if(!ok||value<0)throw DatabaseFailure{};return value;
}
void advance(QSqlDatabase& db,qint64 value){checkedQuery(db,"INSERT INTO bootstrap_settings(key,value) VALUES('recipes_revision',?) ON CONFLICT(key) DO UPDATE SET value=excluded.value",{QString::number(value+1)});}
QVariantList parameters(const v1::RecipeParameters& p){return {p.box_length_mm(),p.box_width_mm(),p.box_height_mm(),p.pallet_length_mm(),p.pallet_width_mm(),int(p.boxes_per_layer()),int(p.default_layers()),p.max_height_mm(),int(p.cycle_ms()),int(p.rotate_boxes())};}
void addVersion(QSqlDatabase& db,const QString& id,quint64 version,const v1::RecipeParameters& p,qint64 time){
    QVariantList values{id,qint64(version)};values.append(parameters(p));values.append(time);
    checkedQuery(db,"INSERT INTO recipe_versions(recipe_id,version,box_length_mm,box_width_mm,box_height_mm,pallet_length_mm,pallet_width_mm,boxes_per_layer,default_layers,max_height_mm,cycle_ms,rotate_boxes,created_at_ms) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?)",values);
}
AuthResult read(QSqlDatabase& db,const std::string& id,quint64 version,bool explicitVersion,bool forTask){
    if(!validId(id)||(explicitVersion&&(version==0||version>quint64(std::numeric_limits<qint64>::max()))))return failure(Code::INVALID_ARGUMENT,v1::BUSINESS_CODE_INVALID_ARGUMENT,"Invalid recipe identity or version");
    QVariantList values{QString::fromStdString(id)};QString selector="v.version=r.latest_version";if(explicitVersion){selector="v.version=?";values.append(qint64(version));}
    auto q=checkedQuery(db,"SELECT "+columns+joined+"WHERE r.recipe_id=? AND "+selector,values);
    if(!q.next())return failure(Code::NOT_FOUND,v1::BUSINESS_CODE_NOT_FOUND,"Recipe version not found");
    const auto value=row(q);if(forTask&&value.archived())return failure(Code::FAILED_PRECONDITION,v1::BUSINESS_CODE_INVALID_STATE,"Archived recipe cannot create new tasks");
    return successful(value);
}
QJsonObject label(const v1::RecipeVersion& recipe){
    const auto& p=recipe.parameters();QJsonObject parameters{{"box_length_mm",p.box_length_mm()},{"box_width_mm",p.box_width_mm()},{"box_height_mm",p.box_height_mm()},{"pallet_length_mm",p.pallet_length_mm()},{"pallet_width_mm",p.pallet_width_mm()},{"boxes_per_layer",int(p.boxes_per_layer())},{"default_layers",int(p.default_layers())},{"max_height_mm",p.max_height_mm()},{"cycle_ms",int(p.cycle_ms())},{"rotate_boxes",p.rotate_boxes()}};
    return {{"recipe_id",QString::fromStdString(recipe.recipe_id())},{"name",QString::fromStdString(recipe.name())},{"parameters",parameters},{"parameter_version",QString::number(recipe.version())},{"metadata_version",QString::number(recipe.metadata_version())},{"archived",recipe.archived()}};
}
}
bool validRecipeParameters(const v1::RecipeParameters& p){
    if(p.boxes_per_layer()>1000000||p.default_layers()>10000||p.cycle_ms()>600000)return false;
    domain::RecipeParameters value;value.boxLengthMm=p.box_length_mm();value.boxWidthMm=p.box_width_mm();value.boxHeightMm=p.box_height_mm();value.palletLengthMm=p.pallet_length_mm();value.palletWidthMm=p.pallet_width_mm();
    value.boxesPerLayer=int(p.boxes_per_layer());value.defaultLayers=int(p.default_layers());value.maxHeightMm=p.max_height_mm();value.cycleMs=int(p.cycle_ms());value.rotateBoxes=p.rotate_boxes();return domain::validateRecipe(value)==domain::Error::None;
}
AuthResult RecipeCatalog::get(const RpcIdentity& identity,const v1::GetRecipeRequest& request){return auth_.queryAuthorized(identity,"/palletizing.v1.RecipeService/GetRecipe",[request](QSqlDatabase& db,const v1::UserInfo&,qint64){return read(db,request.recipe_id(),request.version(),request.has_version(),false);});}
AuthResult RecipeCatalog::snapshotForTask(QSqlDatabase& db,const std::string& id,quint64 version){return read(db,id,version,true,true);}
AuthResult RecipeCatalog::list(const RpcIdentity& identity,const v1::ListRecipesRequest& request){
    return auth_.queryAuthorized(identity,"/palletizing.v1.RecipeService/ListRecipes",[this,request](QSqlDatabase& db,const v1::UserInfo& principal,qint64){
        const auto size=request.page().page_size()==0?50:request.page().page_size();if(size>200)return failure(Code::INVALID_ARGUMENT,v1::BUSINESS_CODE_INVALID_ARGUMENT,"Invalid recipe page size");
        const auto watermark=QString::number(revision(db));QString after=QStringLiteral("");
        if(!request.page().page_token().empty()){
            QJsonObject cursor;if(!auth_.decodeCursor(request.page().page_token(),&cursor)||cursor.size()!=7||cursor["scope"]!="recipes:v1"||cursor["actor"].toString()!=QString::fromStdString(principal.user_id())||cursor["size"].toInt()!=int(size)||
                !cursor["include_archived"].isBool()||cursor["include_archived"].toBool()!=request.include_archived()||!validId(cursor["after"].toString().toStdString()))return failure(Code::INVALID_ARGUMENT,v1::BUSINESS_CODE_INVALID_ARGUMENT,"Invalid recipe cursor");
            if(cursor["revision"].toString()!=watermark)return failure(Code::FAILED_PRECONDITION,v1::BUSINESS_CODE_RESYNC_REQUIRED,"Recipes changed; restart pagination");
            after=cursor["after"].toString();
        }
        auto q=checkedQuery(db,"SELECT "+columns+joined+"WHERE v.version=r.latest_version AND r.recipe_id>? AND (? OR r.archived=0) ORDER BY r.recipe_id LIMIT ?",{after,int(request.include_archived()),int(size)+1});
        v1::ListRecipesResponse result;QString last;
        while(q.next()){
            if(result.recipes_size()==int(size)){result.mutable_page()->set_next_page_token(auth_.signCursor({{"scope","recipes:v1"},{"actor",QString::fromStdString(principal.user_id())},{"size",int(size)},{"include_archived",request.include_archived()},{"after",last},{"revision",watermark}}));break;}
            const auto recipe=row(q);last=QString::fromStdString(recipe.recipe_id());*result.add_recipes()=recipe;
        }
        return successful(result);
    });
}
AuthResult RecipeCatalog::save(const RpcIdentity& identity,const v1::SaveRecipeRequest& request){
    const bool edit=!request.recipe_id().empty();const bool valid=(!edit||validId(request.recipe_id()))&&validDisplayName(request.name())&&request.has_parameters()&&validRecipeParameters(request.parameters());
    QByteArray canonical;if(valid){frame(canonical,"palletizing.recipe-save.v1");frame(canonical,"/palletizing.v1.RecipeService/SaveRecipe");frame(canonical,request.recipe_id());frame(canonical,request.name());integer(canonical,request.context().has_expected_version());integer(canonical,request.context().expected_version());const auto& p=request.parameters();for(auto value:parameters(p))integer(canonical,value.toULongLong());}
    return auth_.mutatePublic(identity,saveMethod,request.context(),canonical,[request,edit](QSqlDatabase& db,const v1::UserInfo&,qint64 time){
        const auto id=edit?QString::fromStdString(request.recipe_id()):QUuid::createUuid().toString(QUuid::WithoutBraces);quint64 version=1,metadataVersion=1;QJsonObject before;
        if(edit){
            auto q=checkedQuery(db,"SELECT "+columns+joined+"WHERE r.recipe_id=? AND v.version=r.latest_version",{id});if(!q.next())return PublicMutation{failure(Code::NOT_FOUND,v1::BUSINESS_CODE_NOT_FOUND,"Recipe not found",id),{{"recipe_id",id}},{}};
            const auto current=row(q);before=label(current);
            if(current.metadata_version()!=request.context().expected_version())return PublicMutation{failure(Code::ABORTED,v1::BUSINESS_CODE_VERSION_CONFLICT,"Recipe metadata version conflict",id,current.metadata_version()),{{"before",before}},{}};
            if(current.archived())return PublicMutation{failure(Code::FAILED_PRECONDITION,v1::BUSINESS_CODE_INVALID_STATE,"Archived recipe cannot be edited",id,current.metadata_version()),{{"before",before}},{}};
            if(current.version()>=quint64(std::numeric_limits<qint64>::max())||current.metadata_version()>=quint64(std::numeric_limits<qint64>::max()))return PublicMutation{failure(Code::FAILED_PRECONDITION,v1::BUSINESS_CODE_INVALID_STATE,"Recipe version exhausted",id,current.metadata_version()),{{"before",before}},{}};
            version=current.version()+1;metadataVersion=current.metadata_version()+1;
        }
        const auto generation=revision(db);if(generation==std::numeric_limits<qint64>::max())return PublicMutation{failure(Code::FAILED_PRECONDITION,v1::BUSINESS_CODE_INVALID_STATE,"Recipe revision exhausted"),{}, {}};
        if(edit)checkedQuery(db,"UPDATE recipes SET name=?,latest_version=?,version=? WHERE recipe_id=?",{QString::fromStdString(request.name()),qint64(version),qint64(metadataVersion),id});
        else checkedQuery(db,"INSERT INTO recipes(recipe_id,name,latest_version,created_at_ms,version) VALUES(?,?,?,?,1)",{id,QString::fromStdString(request.name()),1,time});
        addVersion(db,id,version,request.parameters(),time);advance(db,generation);
        auto selected=checkedQuery(db,"SELECT "+columns+joined+"WHERE r.recipe_id=? AND v.version=r.latest_version",{id});if(!selected.next())throw DatabaseFailure{};
        v1::SaveRecipeResponse result;*result.mutable_recipe()=row(selected);auto* mutation=result.mutable_result();mutation->set_entity_id(id.toStdString());mutation->set_latest_version(metadataVersion);mutation->set_server_time_utc_ms(time);mutation->set_request_id(request.context().request_id());mutation->set_code(v1::BUSINESS_CODE_OK);
        auto reply=successful(result);reply.entity=id.toStdString();reply.version=metadataVersion;return PublicMutation{reply,{{"recipe_id",id},{"before",before},{"after",label(result.recipe())}},{}};
    },valid,edit);
}
AuthResult RecipeCatalog::archive(const RpcIdentity& identity,const v1::ArchiveRecipeRequest& request){
    const bool valid=validId(request.recipe_id());QByteArray canonical;if(valid){frame(canonical,"palletizing.recipe-archive.v1");frame(canonical,"/palletizing.v1.RecipeService/ArchiveRecipe");frame(canonical,request.recipe_id());integer(canonical,request.context().has_expected_version());integer(canonical,request.context().expected_version());}
    return auth_.mutatePublic(identity,archiveMethod,request.context(),canonical,[request](QSqlDatabase& db,const v1::UserInfo&,qint64 time){
        const auto id=QString::fromStdString(request.recipe_id());auto q=checkedQuery(db,"SELECT "+columns+joined+"WHERE r.recipe_id=? AND v.version=r.latest_version",{id});
        if(!q.next())return PublicMutation{failure(Code::NOT_FOUND,v1::BUSINESS_CODE_NOT_FOUND,"Recipe not found",id),{{"recipe_id",id}},{}};
        const auto current=row(q);const auto before=label(current);
        if(current.metadata_version()!=request.context().expected_version())return PublicMutation{failure(Code::ABORTED,v1::BUSINESS_CODE_VERSION_CONFLICT,"Recipe metadata version conflict",id,current.metadata_version()),{{"before",before}},{}};
        if(current.archived())return PublicMutation{failure(Code::FAILED_PRECONDITION,v1::BUSINESS_CODE_INVALID_STATE,"Recipe already archived",id,current.metadata_version()),{{"before",before}},{}};
        const auto generation=revision(db);if(current.metadata_version()>=quint64(std::numeric_limits<qint64>::max())||generation==std::numeric_limits<qint64>::max())return PublicMutation{failure(Code::FAILED_PRECONDITION,v1::BUSINESS_CODE_INVALID_STATE,"Recipe version exhausted",id,current.metadata_version()),{{"before",before}},{}};
        checkedQuery(db,"UPDATE recipes SET archived=1,version=version+1 WHERE recipe_id=?",{id});advance(db,generation);v1::MutationResult result;result.set_entity_id(request.recipe_id());result.set_latest_version(current.metadata_version()+1);result.set_server_time_utc_ms(time);result.set_request_id(request.context().request_id());result.set_code(v1::BUSINESS_CODE_OK);
        auto reply=successful(result);reply.entity=request.recipe_id();reply.version=current.metadata_version()+1;auto after=current;after.set_archived(true);after.set_metadata_version(current.metadata_version()+1);return PublicMutation{reply,{{"before",before},{"after",label(after)}},{}};
    },valid);
}
QString encodeRecipeSnapshot(const v1::RecipeVersion& snapshot){
    if(!validId(snapshot.recipe_id())||!validDisplayName(snapshot.name())||snapshot.version()==0||snapshot.metadata_version()==0||snapshot.version()>quint64(std::numeric_limits<qint64>::max())||snapshot.metadata_version()>quint64(std::numeric_limits<qint64>::max())||snapshot.created_at_utc_ms()<0||!validRecipeParameters(snapshot.parameters()))throw DatabaseFailure{};
    std::string text;google::protobuf::util::JsonPrintOptions options;options.preserve_proto_field_names=true;
    if(!google::protobuf::util::MessageToJsonString(snapshot,&text,options).ok())throw DatabaseFailure{};
    return QString::fromStdString(text);
}
bool decodeRecipeSnapshot(const QString& text,v1::RecipeVersion* output){
    if(!output||text.toUtf8().size()>8192)return false;
    v1::RecipeVersion value;if(!google::protobuf::util::JsonStringToMessage(text.toStdString(),&value).ok()||!validId(value.recipe_id())||value.version()==0||value.metadata_version()==0||value.version()>quint64(std::numeric_limits<qint64>::max())||value.metadata_version()>quint64(std::numeric_limits<qint64>::max())||value.created_at_utc_ms()<0||!validDisplayName(value.name())||!validRecipeParameters(value.parameters()))return false;
    *output=std::move(value);return true;
}
}
