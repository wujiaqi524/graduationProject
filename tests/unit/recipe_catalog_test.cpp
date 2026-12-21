#include "server/recipe_catalog.h"
#include "server/sql_helpers.h"
#include "server/robot_catalog.h"
#include <QTemporaryDir>
#include <QtTest>
#include <future>
using namespace palletizing;
namespace {
using Code=grpc::StatusCode;
const std::string password="temporary recipe test password";
v1::RecipeParameters standard(){v1::RecipeParameters p;p.set_box_length_mm(400);p.set_box_width_mm(300);p.set_box_height_mm(200);p.set_pallet_length_mm(1200);p.set_pallet_width_mm(1000);p.set_boxes_per_layer(9);p.set_default_layers(3);p.set_max_height_mm(2000);p.set_cycle_ms(1000);return p;}
struct Fixture {
    QTemporaryDir dir;DatabaseExecutor db{dir.filePath("server.db"),DatabaseKind::Server};AuthKeys keys;std::unique_ptr<AuthManager> auth;std::unique_ptr<RecipeCatalog> recipes;
    Fixture(){QString error;if(!keys.load(dir.filePath("keys.json"),true,&error))throw std::runtime_error("Fixture key");auth=std::make_unique<AuthManager>(db,keys);if(!auth->initializeAdmin("admin",password,"配方管理员").ok())throw std::runtime_error("Fixture admin");RobotCatalog robots(db,*auth,defaultRobotConfiguration());if(!robots.initialize().ok())throw std::runtime_error("Fixture robots");recipes=std::make_unique<RecipeCatalog>(*auth);}
    v1::LoginResponse login(const std::string& name="admin"){v1::LoginRequest r;r.set_username(name);r.set_password(password);auto result=auth->login(r);v1::LoginResponse reply;if(!result.ok()||!reply.ParseFromArray(result.payload.constData(),int(result.payload.size())))throw std::runtime_error("Fixture login");return reply;}
    static RpcIdentity identity(const v1::LoginResponse& value){return {sha256(QByteArray::fromStdString(value.session_token())),0};}
    static v1::SaveRecipeRequest request(const std::string& id="create"){v1::SaveRecipeRequest q;q.mutable_context()->set_request_id(id);q.set_name("标准配方");*q.mutable_parameters()=standard();return q;}
    static v1::SaveRecipeResponse parsed(const AuthResult& value){v1::SaveRecipeResponse reply;if(!value.ok()||!reply.ParseFromArray(value.payload.constData(),int(value.payload.size())))throw std::runtime_error("Fixture save");return reply;}
    RuntimeResult sql(const QString& text,const QVariantList& values={}){return db.submit([&](QSqlDatabase& database){try{auto q=checkedQuery(database,text,values);return RuntimeResult::success(q.next()?q.value(0):QVariant{});}catch(const DatabaseFailure&){return RuntimeResult::failure(RuntimeCode::StorageFailure,"Fixture SQL rejected");}}).get();}
};
}
class RecipeCatalogTest:public QObject {
    Q_OBJECT
private slots:
    void validationBoundaries(){
        auto p=standard();QVERIFY(validRecipeParameters(p));p.set_box_length_mm(0);QVERIFY(!validRecipeParameters(p));p=standard();p.set_box_width_mm(-1);QVERIFY(!validRecipeParameters(p));
        p=standard();p.set_boxes_per_layer(10);QVERIFY(!validRecipeParameters(p));p=standard();p.set_max_height_mm(599);QVERIFY(!validRecipeParameters(p));p=standard();p.set_rotate_boxes(true);QVERIFY(!validRecipeParameters(p));
        p=standard();p.set_boxes_per_layer(0xffffffffu);QVERIFY(!validRecipeParameters(p));p=standard();p.set_default_layers(0xffffffffu);QVERIFY(!validRecipeParameters(p));p=standard();p.set_cycle_ms(0);QVERIFY(!validRecipeParameters(p));
        Fixture f;auto session=Fixture::identity(f.login());auto q=Fixture::request();q.mutable_parameters()->set_box_height_mm(0);QCOMPARE(f.recipes->save(session,q).code,Code::INVALID_ARGUMENT);QCOMPARE(f.sql("SELECT count(*) FROM recipes").value.toInt(),0);
    }
    void versionsAndPersistedTaskSnapshot(){
        Fixture f;const auto login=f.login();const auto identity=Fixture::identity(login);auto create=Fixture::request();const auto first=Fixture::parsed(f.recipes->save(identity,create));const auto& old=first.recipe();
        const auto copied=f.db.submit([&](QSqlDatabase& db){const auto value=RecipeCatalog::snapshotForTask(db,old.recipe_id(),1);return value.ok()?RuntimeResult::success(value.payload):RuntimeResult::failure(RuntimeCode::StorageFailure,"Snapshot refused");}).get();QVERIFY(copied.ok());
        v1::RecipeVersion snapshot;QVERIFY(snapshot.ParseFromArray(copied.value.toByteArray().constData(),int(copied.value.toByteArray().size())));const auto json=encodeRecipeSnapshot(snapshot);v1::RecipeVersion decoded;QVERIFY(decodeRecipeSnapshot(json,&decoded));QVERIFY(decoded.SerializeAsString()==snapshot.SerializeAsString());
        QVERIFY(f.sql("INSERT INTO tasks(task_id,robot_id,recipe_id,recipe_version,recipe_snapshot_json,boxes_per_layer,status,created_by,created_at_ms) VALUES('snapshot-fixture','robot-001',?,1,?,9,'QUEUED',?,0)",{QString::fromStdString(old.recipe_id()),json,QString::fromStdString(login.user().user_id())}).ok());
        auto edit=create;edit.set_recipe_id(old.recipe_id());edit.set_name("新配方名称");edit.mutable_context()->set_request_id("edit");edit.mutable_context()->set_expected_version(1);edit.mutable_parameters()->set_boxes_per_layer(8);const auto second=Fixture::parsed(f.recipes->save(identity,edit));QCOMPARE(second.recipe().version(),quint64(2));QCOMPARE(second.recipe().metadata_version(),quint64(2));
        v1::GetRecipeRequest get;get.set_recipe_id(old.recipe_id());get.set_version(1);const auto oldRead=f.recipes->get(identity,get);v1::RecipeVersion historical;QVERIFY(historical.ParseFromArray(oldRead.payload.constData(),int(oldRead.payload.size())));QCOMPARE(historical.parameters().boxes_per_layer(),quint32(9));
        QVERIFY(f.sql("SELECT recipe_snapshot_json FROM tasks WHERE task_id='snapshot-fixture'").value.toString()==json);
        QVERIFY(!f.sql("UPDATE recipe_versions SET boxes_per_layer=7 WHERE recipe_id=? AND version=1",{QString::fromStdString(old.recipe_id())}).ok());QVERIFY(!f.sql("UPDATE tasks SET recipe_snapshot_json='{}' WHERE task_id='snapshot-fixture'").ok());
        v1::ArchiveRecipeRequest archive;archive.set_recipe_id(old.recipe_id());archive.mutable_context()->set_request_id("archive");archive.mutable_context()->set_expected_version(2);QVERIFY(f.recipes->archive(identity,archive).ok());
        const auto rejected=f.db.submit([&](QSqlDatabase& db){return RuntimeResult::success(int(RecipeCatalog::snapshotForTask(db,old.recipe_id(),1).code));}).get();QCOMPARE(rejected.value.toInt(),int(Code::FAILED_PRECONDITION));QVERIFY(f.sql("SELECT recipe_snapshot_json FROM tasks WHERE task_id='snapshot-fixture'").value.toString()==json);
    }
    void idempotencyConcurrencyAndRollback(){
        Fixture f;const auto identity=Fixture::identity(f.login());auto create=Fixture::request();const auto first=f.recipes->save(identity,create);QVERIFY(first.ok());for(int i=0;i<100;++i)QVERIFY(f.recipes->save(identity,create).payload==first.payload);
        auto changed=create;changed.set_name("changed");QCOMPARE(f.recipes->save(identity,changed).code,Code::ALREADY_EXISTS);QCOMPARE(f.sql("SELECT count(*) FROM recipe_versions").value.toInt(),1);
        const auto saved=Fixture::parsed(first);auto a=create,b=create;a.set_recipe_id(saved.recipe().recipe_id());b.set_recipe_id(saved.recipe().recipe_id());a.mutable_context()->set_request_id("race-a");b.mutable_context()->set_request_id("race-b");a.mutable_context()->set_expected_version(1);b.mutable_context()->set_expected_version(1);a.mutable_parameters()->set_cycle_ms(1500);b.mutable_parameters()->set_cycle_ms(1600);
        auto pending=std::async(std::launch::async,[&]{return f.recipes->save(identity,a);});const auto right=f.recipes->save(identity,b),left=pending.get();QVERIFY((left.ok()&&right.code==Code::ABORTED)||(right.ok()&&left.code==Code::ABORTED));QCOMPARE(f.sql("SELECT count(*) FROM recipe_versions").value.toInt(),2);
        QVERIFY(f.sql("CREATE TEMP TRIGGER reject_recipe_audit BEFORE INSERT ON operation_logs WHEN NEW.action='/palletizing.v1.RecipeService/SaveRecipe' BEGIN SELECT RAISE(ABORT,'fixture rejection'); END").ok());
        auto failed=a;failed.mutable_context()->set_request_id("rollback");failed.mutable_context()->set_expected_version(2);QCOMPARE(f.recipes->save(identity,failed).code,Code::UNAVAILABLE);QCOMPARE(f.sql("SELECT count(*) FROM recipe_versions").value.toInt(),2);QCOMPARE(f.sql("SELECT value FROM bootstrap_settings WHERE key='recipes_revision'").value.toInt(),2);QCOMPARE(f.sql("SELECT count(*) FROM command_results WHERE request_id='rollback'").value.toInt(),0);
    }
    void rolesAndSignedPagination(){
        Fixture f;const auto admin=Fixture::identity(f.login());for(int i=0;i<2;++i){v1::CreateUserRequest q;q.mutable_context()->set_request_id(i==0?"operator":"viewer");q.set_username(i==0?"operator":"viewer");q.set_display_name("配方用户");q.set_initial_password(password);q.set_role(i==0?v1::ROLE_OPERATOR:v1::ROLE_VIEWER);QVERIFY(f.auth->createUser(admin,q).ok());}
        const auto op=Fixture::identity(f.login("operator")),viewer=Fixture::identity(f.login("viewer"));auto create=Fixture::request();QCOMPARE(f.recipes->save(viewer,create).code,Code::PERMISSION_DENIED);const auto first=Fixture::parsed(f.recipes->save(op,create));create.mutable_context()->set_request_id("second");QVERIFY(f.recipes->save(op,create).ok());
        v1::ListRecipesRequest list;list.mutable_page()->set_page_size(1);const auto result=f.recipes->list(op,list);QVERIFY(result.ok());v1::ListRecipesResponse parsed;QVERIFY(parsed.ParseFromArray(result.payload.constData(),int(result.payload.size())));QVERIFY(!parsed.page().next_page_token().empty());list.mutable_page()->set_page_token(parsed.page().next_page_token());QVERIFY(f.recipes->list(op,list).ok());QCOMPARE(f.recipes->list(viewer,list).code,Code::INVALID_ARGUMENT);
        v1::ArchiveRecipeRequest archive;archive.set_recipe_id(first.recipe().recipe_id());archive.mutable_context()->set_request_id("archive");archive.mutable_context()->set_expected_version(1);QCOMPARE(f.recipes->archive(viewer,archive).code,Code::PERMISSION_DENIED);QVERIFY(f.recipes->archive(op,archive).ok());QCOMPARE(f.recipes->list(op,list).code,Code::FAILED_PRECONDITION);
        list.clear_page();const auto active=f.recipes->list(viewer,list);QVERIFY(parsed.ParseFromArray(active.payload.constData(),int(active.payload.size())));QCOMPARE(parsed.recipes_size(),1);list.set_include_archived(true);const auto all=f.recipes->list(viewer,list);QVERIFY(parsed.ParseFromArray(all.payload.constData(),int(all.payload.size())));QCOMPARE(parsed.recipes_size(),2);
    }
};
QTEST_GUILESS_MAIN(RecipeCatalogTest)
#include "recipe_catalog_test.moc"
