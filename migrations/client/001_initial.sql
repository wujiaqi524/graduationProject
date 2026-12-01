-- @statement
CREATE TABLE IF NOT EXISTS bootstrap_settings (key TEXT PRIMARY KEY, value TEXT NOT NULL) STRICT;
-- @statement
CREATE TABLE server_connections (
 connection_id TEXT PRIMARY KEY, label TEXT NOT NULL, endpoint TEXT NOT NULL,
 tls_ca_path TEXT NOT NULL DEFAULT '', expected_server_id TEXT NOT NULL DEFAULT '',
 expected_robot_id TEXT NOT NULL DEFAULT '', enabled INTEGER NOT NULL CHECK(enabled IN (0,1))) STRICT;
-- @statement
CREATE TABLE robot_cache (
 connection_id TEXT NOT NULL REFERENCES server_connections(connection_id), robot_id TEXT NOT NULL,
 snapshot_json TEXT NOT NULL CHECK(json_valid(snapshot_json)), task_version INTEGER NOT NULL CHECK(task_version>=0),
 boot_id TEXT NOT NULL, last_sample_seq INTEGER NOT NULL CHECK(last_sample_seq>=0), updated_at_ms INTEGER NOT NULL,
 PRIMARY KEY(connection_id,robot_id)) STRICT;
-- @statement
CREATE TABLE event_cache (
 connection_id TEXT NOT NULL REFERENCES server_connections(connection_id), event_seq INTEGER NOT NULL CHECK(event_seq>0),
 event_id TEXT NOT NULL, robot_id TEXT NOT NULL, payload_json TEXT NOT NULL CHECK(json_valid(payload_json)), occurred_at_ms INTEGER NOT NULL,
 PRIMARY KEY(connection_id,event_seq), UNIQUE(connection_id,event_id),
 FOREIGN KEY(connection_id,robot_id) REFERENCES robot_cache(connection_id,robot_id)) STRICT;
-- @statement
CREATE TABLE sync_cursors (
 connection_id TEXT NOT NULL REFERENCES server_connections(connection_id), robot_id TEXT NOT NULL, last_event_seq INTEGER NOT NULL CHECK(last_event_seq>=0),
 boot_id TEXT NOT NULL, saved_at_ms INTEGER NOT NULL, PRIMARY KEY(connection_id,robot_id),
 FOREIGN KEY(connection_id,robot_id) REFERENCES robot_cache(connection_id,robot_id)) STRICT;
-- @statement
CREATE TABLE ui_preferences (key TEXT PRIMARY KEY, value_json TEXT NOT NULL CHECK(json_valid(value_json))) STRICT;
