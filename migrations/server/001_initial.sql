-- @statement
CREATE TABLE IF NOT EXISTS bootstrap_settings (key TEXT PRIMARY KEY, value TEXT NOT NULL) STRICT;
-- @statement
CREATE TABLE users (
 user_id TEXT PRIMARY KEY CHECK(length(user_id)>0), username TEXT NOT NULL COLLATE NOCASE UNIQUE,
 display_name TEXT NOT NULL, password_hash BLOB NOT NULL CHECK(length(password_hash)>=32),
 salt BLOB NOT NULL CHECK(length(salt)>=16), kdf_algorithm TEXT NOT NULL CHECK(kdf_algorithm='PBKDF2-HMAC-SHA256'),
 kdf_iterations INTEGER NOT NULL CHECK(kdf_iterations>=600000), role TEXT NOT NULL CHECK(role IN ('ADMIN','OPERATOR','VIEWER')),
 enabled INTEGER NOT NULL DEFAULT 1 CHECK(enabled IN (0,1)), auth_version INTEGER NOT NULL DEFAULT 1 CHECK(auth_version>0),
 created_at_ms INTEGER NOT NULL CHECK(created_at_ms>=0), version INTEGER NOT NULL DEFAULT 1 CHECK(version>0), UNIQUE(user_id,auth_version), CHECK(length(username) BETWEEN 3 AND 64)) STRICT;
-- @statement
CREATE TABLE sessions (
 session_id TEXT PRIMARY KEY, token_hash BLOB NOT NULL UNIQUE CHECK(length(token_hash)=32),
 user_id TEXT NOT NULL REFERENCES users(user_id), auth_version INTEGER NOT NULL CHECK(auth_version>0),
 created_at_ms INTEGER NOT NULL, expires_at_ms INTEGER NOT NULL CHECK(expires_at_ms>created_at_ms),
 revoked INTEGER NOT NULL DEFAULT 0 CHECK(revoked IN (0,1))) STRICT;
-- @statement
CREATE INDEX sessions_user_expiry ON sessions(user_id,expires_at_ms);
-- @statement
CREATE TABLE robots (
 robot_id TEXT PRIMARY KEY CHECK(length(robot_id)>0), name TEXT NOT NULL, group_name TEXT NOT NULL DEFAULT '',
 mode TEXT NOT NULL CHECK(mode IN ('AUTO','MANUAL','MAINTENANCE')), axis_config_json TEXT NOT NULL CHECK(json_valid(axis_config_json)),
 simulated INTEGER NOT NULL CHECK(simulated IN (0,1)), version INTEGER NOT NULL DEFAULT 1 CHECK(version>0)) STRICT;
-- @statement
CREATE TABLE recipes (
 recipe_id TEXT PRIMARY KEY, name TEXT NOT NULL, archived INTEGER NOT NULL DEFAULT 0 CHECK(archived IN (0,1)),
 latest_version INTEGER NOT NULL CHECK(latest_version>0), created_at_ms INTEGER NOT NULL, version INTEGER NOT NULL DEFAULT 1 CHECK(version>0),
 FOREIGN KEY(recipe_id,latest_version) REFERENCES recipe_versions(recipe_id,version) DEFERRABLE INITIALLY DEFERRED) STRICT;
-- @statement
CREATE TABLE recipe_versions (
 recipe_id TEXT NOT NULL REFERENCES recipes(recipe_id), version INTEGER NOT NULL CHECK(version>0),
 box_length_mm INTEGER NOT NULL CHECK(box_length_mm BETWEEN 1 AND 100000),
 box_width_mm INTEGER NOT NULL CHECK(box_width_mm BETWEEN 1 AND 100000),
 box_height_mm INTEGER NOT NULL CHECK(box_height_mm BETWEEN 1 AND 100000),
 pallet_length_mm INTEGER NOT NULL CHECK(pallet_length_mm BETWEEN 1 AND 100000),
 pallet_width_mm INTEGER NOT NULL CHECK(pallet_width_mm BETWEEN 1 AND 100000),
 boxes_per_layer INTEGER NOT NULL CHECK(boxes_per_layer BETWEEN 1 AND 1000000),
 default_layers INTEGER NOT NULL CHECK(default_layers BETWEEN 1 AND 10000),
 max_height_mm INTEGER NOT NULL CHECK(max_height_mm BETWEEN 1 AND 100000),
 cycle_ms INTEGER NOT NULL CHECK(cycle_ms BETWEEN 10 AND 600000), rotate_boxes INTEGER NOT NULL CHECK(rotate_boxes IN (0,1)),
 created_at_ms INTEGER NOT NULL, PRIMARY KEY(recipe_id,version), UNIQUE(recipe_id,version,boxes_per_layer),
 CHECK(default_layers*box_height_mm<=max_height_mm),
 CHECK(boxes_per_layer <= (pallet_length_mm / CASE rotate_boxes WHEN 1 THEN box_width_mm ELSE box_length_mm END)
                       * (pallet_width_mm / CASE rotate_boxes WHEN 1 THEN box_length_mm ELSE box_width_mm END))) STRICT;
-- @statement
CREATE TRIGGER recipe_versions_no_update BEFORE UPDATE ON recipe_versions BEGIN SELECT RAISE(ABORT,'Recipe versions are immutable'); END;
-- @statement
CREATE TRIGGER recipe_versions_no_delete BEFORE DELETE ON recipe_versions BEGIN SELECT RAISE(ABORT,'Recipe versions cannot be deleted'); END;
-- @statement
CREATE TABLE tasks (
 task_id TEXT PRIMARY KEY, robot_id TEXT NOT NULL REFERENCES robots(robot_id),
 recipe_id TEXT NOT NULL, recipe_version INTEGER NOT NULL, recipe_snapshot_json TEXT NOT NULL CHECK(json_valid(recipe_snapshot_json)),
 boxes_per_layer INTEGER NOT NULL CHECK(boxes_per_layer BETWEEN 1 AND 1000000),
 status TEXT NOT NULL CHECK(status IN ('QUEUED','RUNNING','PAUSED','COMPLETED','CANCELED','FAILED')),
 version INTEGER NOT NULL DEFAULT 1 CHECK(version>0), created_by TEXT NOT NULL REFERENCES users(user_id),
 source_task_id TEXT REFERENCES tasks(task_id), created_at_ms INTEGER NOT NULL CHECK(created_at_ms>=0), started_at_ms INTEGER, ended_at_ms INTEGER, reason TEXT NOT NULL DEFAULT '',
 FOREIGN KEY(recipe_id,recipe_version,boxes_per_layer) REFERENCES recipe_versions(recipe_id,version,boxes_per_layer),
 UNIQUE(task_id,robot_id), UNIQUE(task_id,boxes_per_layer),
 CHECK(started_at_ms IS NULL OR started_at_ms>=created_at_ms),
 CHECK(ended_at_ms IS NULL OR ended_at_ms>=coalesce(started_at_ms,created_at_ms)),
 CHECK(status NOT IN ('RUNNING','PAUSED','COMPLETED','FAILED') OR started_at_ms IS NOT NULL),
 CHECK((status IN ('COMPLETED','CANCELED','FAILED')) = (ended_at_ms IS NOT NULL))) STRICT;
-- @statement
CREATE UNIQUE INDEX one_active_task_per_robot ON tasks(robot_id) WHERE status IN ('RUNNING','PAUSED');
-- @statement
CREATE INDEX tasks_robot_created ON tasks(robot_id,created_at_ms,task_id);
-- @statement
CREATE TRIGGER tasks_snapshot_immutable BEFORE UPDATE OF task_id,robot_id,recipe_id,recipe_version,recipe_snapshot_json,boxes_per_layer,source_task_id ON tasks
 WHEN NEW.task_id IS NOT OLD.task_id OR NEW.robot_id IS NOT OLD.robot_id OR NEW.recipe_id IS NOT OLD.recipe_id
 OR NEW.recipe_version IS NOT OLD.recipe_version OR NEW.recipe_snapshot_json IS NOT OLD.recipe_snapshot_json
 OR NEW.boxes_per_layer IS NOT OLD.boxes_per_layer OR NEW.source_task_id IS NOT OLD.source_task_id
 BEGIN SELECT RAISE(ABORT,'Task identity and recipe snapshot are immutable'); END;
-- @statement
CREATE TRIGGER tasks_state_guard BEFORE UPDATE OF status ON tasks WHEN NEW.status<>OLD.status AND (
 NEW.version<>OLD.version+1 OR NOT (
 (OLD.status='QUEUED' AND NEW.status IN ('RUNNING','CANCELED')) OR
 (OLD.status='RUNNING' AND NEW.status IN ('PAUSED','COMPLETED','CANCELED','FAILED')) OR
 (OLD.status='PAUSED' AND NEW.status IN ('RUNNING','CANCELED','FAILED'))))
 BEGIN SELECT RAISE(ABORT,'Illegal task state transition/version'); END;
-- @statement
CREATE TABLE task_pallets (
 task_id TEXT NOT NULL, side TEXT NOT NULL CHECK(side IN ('LEFT','RIGHT')), enabled INTEGER NOT NULL CHECK(enabled IN (0,1)),
 target_layers INTEGER NOT NULL, boxes_per_layer INTEGER NOT NULL, completed_boxes INTEGER NOT NULL DEFAULT 0,
 PRIMARY KEY(task_id,side), FOREIGN KEY(task_id,boxes_per_layer) REFERENCES tasks(task_id,boxes_per_layer),
 CHECK((enabled=0 AND target_layers=0 AND completed_boxes=0) OR
       (enabled=1 AND target_layers BETWEEN 1 AND 10000 AND completed_boxes BETWEEN 0 AND target_layers*boxes_per_layer))) STRICT;
-- @statement
CREATE TRIGGER task_pallet_target_immutable BEFORE UPDATE OF task_id,side,enabled,target_layers,boxes_per_layer ON task_pallets
 WHEN NEW.task_id IS NOT OLD.task_id OR NEW.side IS NOT OLD.side OR NEW.enabled IS NOT OLD.enabled
 OR NEW.target_layers IS NOT OLD.target_layers OR NEW.boxes_per_layer IS NOT OLD.boxes_per_layer OR NEW.source_task_id IS NOT OLD.source_task_id
 BEGIN SELECT RAISE(ABORT,'Pallet targets are immutable'); END;
-- @statement
CREATE TABLE task_run_segments (
 segment_id TEXT PRIMARY KEY, task_id TEXT NOT NULL REFERENCES tasks(task_id), started_at_ms INTEGER NOT NULL,
 ended_at_ms INTEGER, checkpoint_at_ms INTEGER NOT NULL CHECK(checkpoint_at_ms>=started_at_ms),
 duration_ms INTEGER NOT NULL CHECK(duration_ms>=0), CHECK(ended_at_ms IS NULL OR ended_at_ms>=checkpoint_at_ms)) STRICT;
-- @statement
CREATE UNIQUE INDEX one_open_run_segment ON task_run_segments(task_id) WHERE ended_at_ms IS NULL;
-- @statement
CREATE TABLE command_results (
 user_id TEXT NOT NULL REFERENCES users(user_id), request_id TEXT NOT NULL CHECK(length(request_id) BETWEEN 1 AND 128),
 method TEXT NOT NULL, payload_hash BLOB NOT NULL CHECK(length(payload_hash)=32),
 payload_hash_algorithm TEXT NOT NULL CHECK(payload_hash_algorithm IN ('SHA256','HMAC-SHA256')),
 payload_hash_key_id TEXT, canonical_version INTEGER NOT NULL DEFAULT 1 CHECK(canonical_version>0),
 result_code TEXT NOT NULL,
 grpc_code INTEGER NOT NULL CHECK(grpc_code BETWEEN 0 AND 16), result_body BLOB NOT NULL,
 entity_id TEXT NOT NULL, entity_version INTEGER NOT NULL CHECK(entity_version>=0), server_time_ms INTEGER NOT NULL,
 PRIMARY KEY(user_id,request_id),
 CHECK((payload_hash_algorithm='SHA256' AND payload_hash_key_id IS NULL) OR
       (payload_hash_algorithm='HMAC-SHA256' AND payload_hash_key_id IS NOT NULL AND length(payload_hash_key_id)>0))) STRICT;
-- @statement
CREATE TABLE alarms (
 alarm_id TEXT PRIMARY KEY, robot_id TEXT NOT NULL REFERENCES robots(robot_id), task_id TEXT,
 code TEXT NOT NULL, severity TEXT NOT NULL CHECK(severity IN ('INFO','WARNING','ERROR','CRITICAL')),
 blocking INTEGER NOT NULL CHECK(blocking IN (0,1)), occurred_at_ms INTEGER NOT NULL,
 version INTEGER NOT NULL DEFAULT 1 CHECK(version>0), acknowledged_at_ms INTEGER, acknowledged_by TEXT REFERENCES users(user_id), recovered_at_ms INTEGER,
 FOREIGN KEY(task_id,robot_id) REFERENCES tasks(task_id,robot_id),
 CHECK((acknowledged_at_ms IS NULL) = (acknowledged_by IS NULL)),
 CHECK(acknowledged_at_ms IS NULL OR acknowledged_at_ms>=occurred_at_ms),
 CHECK(recovered_at_ms IS NULL OR recovered_at_ms>=occurred_at_ms)) STRICT;
-- @statement
CREATE UNIQUE INDEX one_active_alarm_code ON alarms(robot_id,code) WHERE recovered_at_ms IS NULL;
-- @statement
CREATE INDEX alarms_robot_time ON alarms(robot_id,occurred_at_ms,alarm_id);
-- @statement
CREATE TABLE business_events (
 event_seq INTEGER PRIMARY KEY AUTOINCREMENT, event_id TEXT NOT NULL UNIQUE,
 robot_id TEXT REFERENCES robots(robot_id), task_id TEXT, kind TEXT NOT NULL,
 payload_json TEXT NOT NULL CHECK(json_valid(payload_json)), occurred_at_ms INTEGER NOT NULL,
 UNIQUE(event_id,robot_id,task_id), CHECK(task_id IS NULL OR robot_id IS NOT NULL),
 FOREIGN KEY(task_id,robot_id) REFERENCES tasks(task_id,robot_id)) STRICT;
-- @statement
CREATE INDEX events_robot_seq ON business_events(robot_id,event_seq);
-- @statement
CREATE INDEX events_task_time ON business_events(task_id,occurred_at_ms,event_seq);
-- @statement
CREATE TABLE telemetry_samples (
 robot_id TEXT NOT NULL REFERENCES robots(robot_id), boot_id TEXT NOT NULL, sample_seq INTEGER NOT NULL CHECK(sample_seq>0),
 sampled_at_ms INTEGER NOT NULL, task_id TEXT, state_payload_json TEXT NOT NULL CHECK(json_valid(state_payload_json)),
 PRIMARY KEY(robot_id,boot_id,sample_seq), FOREIGN KEY(task_id,robot_id) REFERENCES tasks(task_id,robot_id)) STRICT;
-- @statement
CREATE INDEX telemetry_robot_time ON telemetry_samples(robot_id,sampled_at_ms,sample_seq);
-- @statement
CREATE TABLE production_records (
 record_id TEXT PRIMARY KEY, task_id TEXT NOT NULL, robot_id TEXT NOT NULL,
 side TEXT NOT NULL CHECK(side IN ('LEFT','RIGHT')), placement_seq INTEGER NOT NULL CHECK(placement_seq>0),
 box_delta INTEGER NOT NULL CHECK(box_delta=1), pallet_delta INTEGER NOT NULL CHECK(pallet_delta IN (0,1)),
 completed_at_ms INTEGER NOT NULL, event_id TEXT NOT NULL UNIQUE REFERENCES business_events(event_id),
 FOREIGN KEY(event_id,robot_id,task_id) REFERENCES business_events(event_id,robot_id,task_id),
 FOREIGN KEY(task_id,robot_id) REFERENCES tasks(task_id,robot_id), FOREIGN KEY(task_id,side) REFERENCES task_pallets(task_id,side),
 UNIQUE(task_id,placement_seq)) STRICT;
-- @statement
CREATE INDEX production_robot_time ON production_records(robot_id,completed_at_ms,record_id);
-- @statement
CREATE TABLE operation_logs (
 log_id INTEGER PRIMARY KEY AUTOINCREMENT, actor_id TEXT REFERENCES users(user_id), request_id TEXT,
 robot_id TEXT REFERENCES robots(robot_id), task_id TEXT, action TEXT NOT NULL,
 before_after_json TEXT NOT NULL CHECK(json_valid(before_after_json)), result_code TEXT NOT NULL, occurred_at_ms INTEGER NOT NULL,
 CHECK(task_id IS NULL OR robot_id IS NOT NULL),
 FOREIGN KEY(task_id,robot_id) REFERENCES tasks(task_id,robot_id)) STRICT;
-- @statement
CREATE INDEX audit_actor_time ON operation_logs(actor_id,occurred_at_ms,log_id);
-- @statement
CREATE INDEX audit_request ON operation_logs(actor_id,request_id);
-- @statement
CREATE INDEX telemetry_task_time ON telemetry_samples(task_id,sampled_at_ms,sample_seq);
