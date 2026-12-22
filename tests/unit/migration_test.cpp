#include "common/database.h"
#include "common/migrations.h"
#include "common/sqlite_store.h"
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QVariant>
#include <QtTest>
using namespace palletizing;
class MigrationTest : public QObject {
    Q_OBJECT
    static QVariant scalar(QSqlDatabase& db, const QString& sql) {
        QSqlQuery query(db);
        if (!query.exec(sql) || !query.next()) return {};
        return query.value(0);
    }
    static bool exec(QSqlDatabase& db, const QString& sql) {
        QSqlQuery query(db); return query.exec(sql);
    }
    static bool seed(QSqlDatabase& db) {
        return exec(db,"BEGIN") &&
        exec(db,"INSERT INTO users(user_id,username,display_name,password_hash,salt,kdf_algorithm,kdf_iterations,role,enabled,auth_version,created_at_ms) VALUES('u1','operator','合成操作员',zeroblob(32),zeroblob(16),'PBKDF2-HMAC-SHA256',600000,'OPERATOR',1,1,0)") &&
        exec(db,"INSERT INTO robots VALUES('r1','机器人一','A','AUTO','[]',1,1)") &&
        exec(db,"INSERT INTO robots VALUES('r2','机器人二','A','AUTO','[]',1,1)") &&
        exec(db,"INSERT INTO recipes(recipe_id,name,archived,latest_version,created_at_ms) VALUES('recipe','配方',0,1,0)") &&
        exec(db,"INSERT INTO recipe_versions VALUES('recipe',1,300,200,200,1200,1000,10,3,2000,1000,0,0)") &&
        exec(db,"INSERT INTO tasks(task_id,robot_id,recipe_id,recipe_version,recipe_snapshot_json,boxes_per_layer,status,created_by,created_at_ms) VALUES('t1','r1','recipe',1,'{}',10,'QUEUED','u1',0)") &&
        exec(db,"INSERT INTO tasks(task_id,robot_id,recipe_id,recipe_version,recipe_snapshot_json,boxes_per_layer,status,created_by,created_at_ms) VALUES('t2','r1','recipe',1,'{}',10,'QUEUED','u1',0)") &&
        exec(db,"INSERT INTO task_pallets VALUES('t1','LEFT',1,3,10,0)") && exec(db,"INSERT INTO task_pallets VALUES('t1','RIGHT',1,2,10,0)") && exec(db,"COMMIT");
    }
private slots:
    void freshReopenAndLegacyAdoption() {
        QTemporaryDir temp; QVERIFY(temp.isValid()); QString error;
        const auto path = temp.filePath(QStringLiteral("服务端.db"));
        QVERIFY(writeSetting(path,"last_endpoint","127.0.0.1:50051",&error));
        QVERIFY2(initializeDatabase(path,DatabaseKind::Server,&error),qPrintable(error));
        QVERIFY2(initializeDatabase(path,DatabaseKind::Server,&error),qPrintable(error));
        QString value; QVERIFY(readSetting(path,"last_endpoint",&value,&error)); QCOMPARE(value,QString("127.0.0.1:50051"));
        QVERIFY(withSqliteDatabase(path,&error,[&](QSqlDatabase& db,QString*) {
            return scalar(db,"PRAGMA user_version").toInt()==4 && scalar(db,"SELECT count(*) FROM schema_migrations").toInt()==4
                && scalar(db,"PRAGMA integrity_check").toString()=="ok" && scalar(db,"PRAGMA foreign_keys").toInt()==1;
        }));
        QVERIFY(!initializeDatabase(path,DatabaseKind::Client,&error)); QVERIFY(error.contains("mismatch"));
        const auto clientPath=temp.filePath("client.db");
        QVERIFY(initializeDatabase(clientPath,DatabaseKind::Client,&error));
        QVERIFY(withSqliteDatabase(clientPath,&error,[&](QSqlDatabase& db,QString*) {
            return scalar(db,"SELECT count(*) FROM sqlite_master WHERE name='robots'").toInt()==0
                && scalar(db,"SELECT count(*) FROM sqlite_master WHERE name='sync_cursors'").toInt()==1;
        }));
    }
    void failingUpgradeRollsBackEverythingPending() {
        QTemporaryDir temp; QString error; const auto path=temp.filePath("rollback.db");
        QVERIFY(initializeDatabase(path,DatabaseKind::Server,&error));
        QVERIFY(withSqliteDatabase(path,&error,[&](QSqlDatabase& db,QString* e) {
            auto migrations=bundledMigrations(DatabaseKind::Server);
            migrations.append({5,"deliberate_failure",{"CREATE TABLE temporary_upgrade (id INTEGER)","INSERT INTO no_such_table VALUES(1)"}});
            const bool rejected=!migrateDatabase(db,DatabaseKind::Server,migrations,e);
            return rejected && scalar(db,"PRAGMA user_version").toInt()==4
                && scalar(db,"SELECT count(*) FROM sqlite_master WHERE name='temporary_upgrade'").toInt()==0
                && scalar(db,"SELECT count(*) FROM schema_migrations").toInt()==4;
        }));
        QVERIFY(error.contains("Migration 5"));
        QVERIFY(initializeDatabase(path,DatabaseKind::Server,&error));
    }
    void v1UpgradePreservesRowsAndRepairsTriggerAtomically(){
        QTemporaryDir temp;QString error;const auto path=temp.filePath("v1.db");
        QVERIFY2(withSqliteDatabase(path,&error,[&](QSqlDatabase& db,QString* e){
            const auto migrations=bundledMigrations(DatabaseKind::Server);const QList<Migration> old{migrations.front()};
            if(!migrateDatabase(db,DatabaseKind::Server,old,e)||!seed(db))return false;
            const auto checksum=scalar(db,"SELECT checksum FROM schema_migrations WHERE version=1").toString();
            auto broken=migrations;broken[1].statements.append("INSERT INTO no_such_table VALUES(1)");
            if(migrateDatabase(db,DatabaseKind::Server,broken,e)||scalar(db,"PRAGMA user_version").toInt()!=1)return false;
            if(!scalar(db,"SELECT sql FROM sqlite_master WHERE name='task_pallet_target_immutable'").toString().contains("NEW.source_task_id"))return false;
            if(scalar(db,"SELECT count(*) FROM bootstrap_settings WHERE key='tasks_revision'").toInt()!=0)return false;
            if(!migrateDatabase(db,DatabaseKind::Server,migrations,e))return false;
            if(scalar(db,"SELECT checksum FROM schema_migrations WHERE version=1").toString()!=checksum)return false;
            if(scalar(db,"SELECT count(*) FROM tasks").toInt()!=2||scalar(db,"SELECT count(*) FROM task_pallets").toInt()!=2)return false;
            if(!exec(db,"UPDATE task_pallets SET target_layers=target_layers,task_id=task_id,side=side,enabled=enabled,boxes_per_layer=boxes_per_layer WHERE task_id='t1'"))return false;
            QSqlQuery changed(db);if(changed.exec("UPDATE task_pallets SET target_layers=4 WHERE task_id='t1' AND side='LEFT'")||!changed.lastError().text().contains("Pallet targets are immutable"))return false;
            if(!exec(db,"UPDATE task_pallets SET completed_boxes=1 WHERE task_id='t1' AND side='LEFT'"))return false;
            if(!exec(db,"ALTER TABLE business_events RENAME TO renamed_events")||!exec(db,"ALTER TABLE renamed_events RENAME TO business_events"))return false;
            if(!exec(db,"BEGIN")||!exec(db,"UPDATE bootstrap_settings SET value='9223372036854775807' WHERE key='tasks_revision'"))return false;
            if(exec(db,"UPDATE task_pallets SET completed_boxes=2 WHERE task_id='t1' AND side='LEFT'")||!exec(db,"ROLLBACK"))return false;
            return scalar(db,"SELECT completed_boxes FROM task_pallets WHERE task_id='t1' AND side='LEFT'").toInt()==1
                &&scalar(db,"PRAGMA user_version").toInt()==4&&scalar(db,"PRAGMA integrity_check").toString()=="ok";
        }),qPrintable(error));
    }
    void v2RunSegmentsSurviveClockMigration(){
        QTemporaryDir temp;QString error;
        QVERIFY2(withSqliteDatabase(temp.filePath("v2.db"),&error,[&](QSqlDatabase& db,QString* e){
            const auto all=bundledMigrations(DatabaseKind::Server);const QList<Migration> old{all[0],all[1]};
            if(!migrateDatabase(db,DatabaseKind::Server,old,e)||!seed(db))return false;
            if(!exec(db,"INSERT INTO task_run_segments(segment_id,task_id,started_at_ms,ended_at_ms,checkpoint_at_ms,duration_ms) VALUES('old','t1',0,10,10,5)"))return false;
            auto broken=all;broken[2].statements.append("INSERT INTO no_such_table VALUES(1)");
            if(migrateDatabase(db,DatabaseKind::Server,broken,e)||scalar(db,"PRAGMA user_version").toInt()!=2)return false;
            if(scalar(db,"SELECT count(*) FROM pragma_table_info('task_run_segments') WHERE name='boot_id'").toInt()!=0)return false;
            if(!migrateDatabase(db,DatabaseKind::Server,all,e))return false;
            if(scalar(db,"SELECT duration_ms FROM task_run_segments WHERE segment_id='old'").toInt()!=5)return false;
            if(!scalar(db,"SELECT boot_id='' AND started_steady_ms IS NULL FROM task_run_segments WHERE segment_id='old'").toBool())return false;
            if(exec(db,"INSERT INTO task_run_segments(segment_id,task_id,started_at_ms,checkpoint_at_ms,duration_ms) VALUES('bad','t1',20,20,0)"))return false;
            if(!exec(db,"INSERT INTO task_run_segments(segment_id,task_id,started_at_ms,checkpoint_at_ms,duration_ms,boot_id,started_steady_ms) VALUES('new','t1',20,20,0,'boot',5)"))return false;
            if(exec(db,"UPDATE task_run_segments SET started_steady_ms=6 WHERE segment_id='new'"))return false;
            return scalar(db,"PRAGMA user_version").toInt()==4&&scalar(db,"PRAGMA integrity_check").toString()=="ok";
        }),qPrintable(error));
    }
    void v3ProductionUpgradeBackfillsSummariesAtomically(){
        QTemporaryDir temp;QString error;QVERIFY2(withSqliteDatabase(temp.filePath("v3.db"),&error,[&](QSqlDatabase& db,QString* e){
            const auto all=bundledMigrations(DatabaseKind::Server);const QList<Migration> old{all[0],all[1],all[2]};
            if(!migrateDatabase(db,DatabaseKind::Server,old,e)||!seed(db))return false;
            if(!exec(db,"UPDATE tasks SET status='RUNNING',version=2,started_at_ms=0 WHERE task_id='t1'")||!exec(db,"INSERT INTO task_run_segments(segment_id,task_id,started_at_ms,ended_at_ms,checkpoint_at_ms,duration_ms) VALUES('old','t1',0,100,100,70)")||!exec(db,"UPDATE task_pallets SET completed_boxes=CASE side WHEN 'LEFT' THEN 3 ELSE 2 END WHERE task_id='t1'")||!exec(db,"UPDATE tasks SET status='CANCELED',version=3,ended_at_ms=100,reason='legacy-cancel' WHERE task_id='t1'"))return false;
            for(int n=1;n<=5;++n){if(!exec(db,QString("INSERT INTO business_events(event_id,robot_id,task_id,kind,payload_json,occurred_at_ms) VALUES('event-%1','r1','t1','BOX_PLACED','{}',100)").arg(n))||!exec(db,QString("INSERT INTO production_records(record_id,task_id,robot_id,side,placement_seq,box_delta,pallet_delta,completed_at_ms,event_id) VALUES('record-%1','t1','r1','%2',%1,1,0,100,'event-%1')").arg(n).arg(n%2?"LEFT":"RIGHT")))return false;}
            const auto checksum=scalar(db,"SELECT group_concat(checksum,'|') FROM (SELECT checksum FROM schema_migrations ORDER BY version)").toString();auto broken=all;broken[3].statements.append("INSERT INTO absent_table VALUES(1)");
            if(migrateDatabase(db,DatabaseKind::Server,broken,e)||scalar(db,"PRAGMA user_version").toInt()!=3||scalar(db,"SELECT count(*) FROM pragma_table_info('production_records') WHERE name='source_boot_id'").toInt()!=0||scalar(db,"SELECT count(*) FROM sqlite_master WHERE name='task_summaries'").toInt()!=0)return false;
            if(!migrateDatabase(db,DatabaseKind::Server,all,e))return false;
            if(scalar(db,"SELECT group_concat(checksum,'|') FROM (SELECT checksum FROM schema_migrations WHERE version<=3 ORDER BY version)").toString()!=checksum)return false;
            if(!scalar(db,"SELECT completed_boxes=5 AND target_boxes=50 AND completed_pallets=0 AND effective_run_ms=70 AND natural_elapsed_ms=100 AND status='CANCELED' FROM task_summaries WHERE task_id='t1'").toBool())return false;
            if(scalar(db,"SELECT count(*) FROM production_records WHERE source_boot_id IS NULL AND expected_task_version IS NULL").toInt()!=5)return false;
            if(exec(db,"UPDATE task_summaries SET reason='changed'")||exec(db,"DELETE FROM task_summaries")||exec(db,"UPDATE production_records SET placement_seq=10"))return false;
            return scalar(db,"PRAGMA user_version").toInt()==4&&scalar(db,"PRAGMA integrity_check").toString()=="ok";
        }),qPrintable(error));
    }
    void v3MissingTerminalPalletRejectsUpgrade(){QTemporaryDir temp;QString error;QVERIFY(withSqliteDatabase(temp.filePath("invalid-v3.db"),&error,[&](QSqlDatabase& db,QString* e){const auto all=bundledMigrations(DatabaseKind::Server);const QList<Migration> old{all[0],all[1],all[2]};if(!migrateDatabase(db,DatabaseKind::Server,old,e)||!seed(db)||!exec(db,"UPDATE tasks SET status='CANCELED',version=2,ended_at_ms=0 WHERE task_id='t2'"))return false;return !migrateDatabase(db,DatabaseKind::Server,all,e)&&scalar(db,"PRAGMA user_version").toInt()==3&&scalar(db,"SELECT count(*) FROM schema_migrations").toInt()==3;}));}
    void failedFirstInstallIsEmptyAndRecoverable() {
        QTemporaryDir temp; QString error; const auto path=temp.filePath("new.db");
        QVERIFY(withSqliteDatabase(path,&error,[&](QSqlDatabase& db,QString* e) {
            auto migrations=bundledMigrations(DatabaseKind::Client); migrations[0].statements.append("THIS IS INVALID SQL");
            return !migrateDatabase(db,DatabaseKind::Client,migrations,e)
                && scalar(db,"PRAGMA user_version").toInt()==0
                && scalar(db,"PRAGMA application_id").toInt()==0
                && scalar(db,"SELECT count(*) FROM sqlite_master WHERE type='table'").toInt()==0;
        }));
        QVERIFY(initializeDatabase(path,DatabaseKind::Client,&error));
    }
    void driftFutureVersionAndUnknownDatabaseRejected() {
        QTemporaryDir temp; QString error; const auto path=temp.filePath("drift.db");
        QVERIFY(initializeDatabase(path,DatabaseKind::Server,&error));
        QVERIFY(withSqliteDatabase(path,&error,[&](QSqlDatabase& db,QString* e) {
            auto changed=bundledMigrations(DatabaseKind::Server); changed[0].statements.append("SELECT 1");
            if (migrateDatabase(db,DatabaseKind::Server,changed,e) || !e->contains("checksum")) return false;
            if (!exec(db,"PRAGMA user_version=99")) return false;
            return !migrateDatabase(db,DatabaseKind::Server,bundledMigrations(DatabaseKind::Server),e) && e->contains("newer");
        }));
        const auto unknown=temp.filePath("unknown.db");
        QVERIFY(withSqliteDatabase(unknown,&error,[&](QSqlDatabase& db,QString* e) {
            return exec(db,"CREATE TABLE unrelated (id INTEGER)") && !migrateDatabase(db,DatabaseKind::Client,bundledMigrations(DatabaseKind::Client),e)
                && scalar(db,"SELECT count(*) FROM sqlite_master WHERE name='unrelated'").toInt()==1;
        }));
    }
    void idempotencyKeyAndCursorScope() {
        QTemporaryDir temp; QString error;
        const auto serverPath=temp.filePath("server.db"),clientPath=temp.filePath("client.db");
        QVERIFY(initializeDatabase(serverPath,DatabaseKind::Server,&error));
        QVERIFY(withSqliteDatabase(serverPath,&error,[&](QSqlDatabase& db,QString*) {
            if (!seed(db)) return false;
            const auto insert=QStringLiteral("INSERT INTO command_results(user_id,request_id,method,payload_hash,payload_hash_algorithm,result_code,grpc_code,result_body,entity_id,entity_version,server_time_ms) VALUES('u1','req-1','Task.Execute',zeroblob(32),'SHA256','OK',0,x'00','t1',1,3)");
            if (!exec(db,insert) || exec(db,insert)) return false;
            auto changed=insert; changed.replace("Task.Execute","Recipe.Save");
            if (exec(db,changed)) return false;
            changed=insert; changed.replace("'req-1'","'req-2'");changed.replace("'SHA256'","'HMAC-SHA256'");
            return !exec(db,changed) && scalar(db,"SELECT count(*) FROM command_results").toInt()==1;
        }));
        QVERIFY(initializeDatabase(clientPath,DatabaseKind::Client,&error));
        QVERIFY(withSqliteDatabase(clientPath,&error,[&](QSqlDatabase& db,QString*) {
            if (!exec(db,"INSERT INTO server_connections(connection_id,label,endpoint,enabled) VALUES('c1','server','127.0.0.1:50051',1)")) return false;
            if (!exec(db,"INSERT INTO robot_cache VALUES('c1','r1','{}',1,'boot',1,1)") || !exec(db,"INSERT INTO robot_cache VALUES('c1','r2','{}',1,'boot',1,1)")) return false;
            if (!exec(db,"INSERT INTO sync_cursors VALUES('c1','r1',10,'boot',1)") || !exec(db,"INSERT INTO sync_cursors VALUES('c1','r2',2,'boot',1)")) return false;
            if (!exec(db,"UPDATE sync_cursors SET last_event_seq=20 WHERE connection_id='c1' AND robot_id='r1'")) return false;
            if (scalar(db,"SELECT last_event_seq FROM sync_cursors WHERE robot_id='r2'").toInt()!=2) return false;
            if (!exec(db,"BEGIN") || !exec(db,"INSERT INTO event_cache VALUES('c1',21,'event-21','r1','{}',1)")) return false;
            if (!exec(db,"UPDATE sync_cursors SET last_event_seq=21 WHERE robot_id='r1'")) return false;
            if (exec(db,"INSERT INTO event_cache VALUES('c1',22,'event-21','r1','{}',1)")) return false;
            return exec(db,"ROLLBACK") && scalar(db,"SELECT last_event_seq FROM sync_cursors WHERE robot_id='r1'").toInt()==20
                && scalar(db,"SELECT count(*) FROM event_cache").toInt()==0;
        }));
    }
    void schemaGuardsAndTransactionRollback() {
        QTemporaryDir temp; QString error; const auto path=temp.filePath("constraints.db");
        QVERIFY(initializeDatabase(path,DatabaseKind::Server,&error));
        QVERIFY2(withSqliteDatabase(path,&error,[&](QSqlDatabase& db,QString*) {
            if (!seed(db)) return false;
            if (!exec(db,"INSERT INTO telemetry_samples VALUES('r1','boot',1,1,'t1','{}')")) return false;
            if (exec(db,"INSERT INTO telemetry_samples VALUES('r2','boot',1,1,'t1','{}')")) return false;
            if (exec(db,"UPDATE robots SET version=1.5 WHERE robot_id='r1'")) return false;
            if (exec(db,"UPDATE robots SET robot_id=NULL WHERE robot_id='r2'")) return false;
            if (exec(db,"UPDATE users SET kdf_iterations=100000 WHERE user_id='u1'")) return false;
            if (exec(db,"UPDATE recipe_versions SET boxes_per_layer=1 WHERE recipe_id='recipe'")) return false;
            if (exec(db,"UPDATE tasks SET recipe_snapshot_json='{\"changed\":true}' WHERE task_id='t1'")) return false;
            if (exec(db,"UPDATE tasks SET status='PAUSED',version=2,started_at_ms=1 WHERE task_id='t1'")) return false;
            if (exec(db,"UPDATE tasks SET status='RUNNING',started_at_ms=1 WHERE task_id='t1'")) return false;
            if (!exec(db,"UPDATE tasks SET status='RUNNING',version=2,started_at_ms=1 WHERE task_id='t1'")) return false;
            if (exec(db,"UPDATE tasks SET status='RUNNING',version=2,started_at_ms=1 WHERE task_id='t2'")) return false;
            if (exec(db,"INSERT INTO tasks(task_id,robot_id,recipe_id,recipe_version,recipe_snapshot_json,boxes_per_layer,status,created_by,created_at_ms) VALUES('orphan','missing','recipe',1,'{}',10,'QUEUED','u1',0)")) return false;
            if (exec(db,"UPDATE task_pallets SET completed_boxes=31 WHERE task_id='t1' AND side='LEFT'")) return false;
            if (exec(db,"UPDATE task_pallets SET target_layers=4 WHERE task_id='t1' AND side='LEFT'")) return false;
            if (!exec(db,"BEGIN") || !exec(db,"UPDATE task_pallets SET completed_boxes=1 WHERE task_id='t1' AND side='LEFT'")) return false;
            if (!exec(db,"INSERT INTO business_events(event_id,robot_id,task_id,kind,payload_json,occurred_at_ms) VALUES('event-1','r1','t1','BOX_PLACED','{}',2)")) return false;
            if (!exec(db,"INSERT INTO production_records(record_id,task_id,robot_id,side,placement_seq,box_delta,pallet_delta,completed_at_ms,event_id) VALUES('p1','t1','r1','LEFT',1,1,0,2,'event-1')")) return false;
            if (!exec(db,"INSERT INTO business_events(event_id,robot_id,kind,payload_json,occurred_at_ms) VALUES('wrong-event','r2','BOX_PLACED','{}',2)")) return false;
            if (exec(db,"INSERT INTO production_records(record_id,task_id,robot_id,side,placement_seq,box_delta,pallet_delta,completed_at_ms,event_id) VALUES('wrong-p','t1','r1','LEFT',2,1,0,2,'wrong-event')")) return false;
            // A duplicate placement must fail; the caller then rolls back the whole unit of work.
            if (exec(db,"INSERT INTO production_records(record_id,task_id,robot_id,side,placement_seq,box_delta,pallet_delta,completed_at_ms,event_id) VALUES('p2','t1','r1','LEFT',1,1,0,2,'event-1')")) return false;
            if (!exec(db,"ROLLBACK")) return false;
            if (scalar(db,"SELECT completed_boxes FROM task_pallets WHERE task_id='t1' AND side='LEFT'").toInt()!=0) return false;
            if (scalar(db,"SELECT count(*) FROM business_events").toInt()!=0 || scalar(db,"SELECT count(*) FROM production_records").toInt()!=0) return false;
            if (!exec(db,"INSERT INTO alarms VALUES('a1','r1','t1','FEED','ERROR',1,2,1,NULL,NULL,NULL)")) return false;
            if (exec(db,"INSERT INTO alarms VALUES('a2','r1','t1','FEED','ERROR',1,3,1,NULL,NULL,NULL)")) return false;
            if (!exec(db,"UPDATE alarms SET acknowledged_at_ms=4,acknowledged_by='u1' WHERE alarm_id='a1'")) return false;
            return scalar(db,"SELECT recovered_at_ms IS NULL FROM alarms WHERE alarm_id='a1'").toBool();
        }),qPrintable(error));
    }
};
QTEST_GUILESS_MAIN(MigrationTest)
#include "migration_test.moc"
