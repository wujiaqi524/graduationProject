-- @statement
ALTER TABLE production_records ADD COLUMN source_boot_id TEXT CHECK(source_boot_id IS NULL OR length(source_boot_id) BETWEEN 1 AND 128);
-- @statement
ALTER TABLE production_records ADD COLUMN expected_task_version INTEGER CHECK(expected_task_version IS NULL OR expected_task_version>0);
-- @statement
ALTER TABLE production_records ADD COLUMN side_box INTEGER CHECK(side_box IS NULL OR side_box>0);
-- @statement
ALTER TABLE production_records ADD COLUMN layer_index INTEGER CHECK(layer_index IS NULL OR layer_index BETWEEN 1 AND 10000);
-- @statement
ALTER TABLE production_records ADD COLUMN box_index_in_layer INTEGER CHECK(box_index_in_layer IS NULL OR box_index_in_layer BETWEEN 0 AND 999999);
-- @statement
CREATE TRIGGER production_callback_shape BEFORE INSERT ON production_records
 WHEN (NEW.source_boot_id IS NOT NULL OR NEW.expected_task_version IS NOT NULL OR NEW.side_box IS NOT NULL OR NEW.layer_index IS NOT NULL OR NEW.box_index_in_layer IS NOT NULL)
 AND (NEW.source_boot_id IS NULL OR NEW.expected_task_version IS NULL OR NEW.side_box IS NULL OR NEW.layer_index IS NULL OR NEW.box_index_in_layer IS NULL)
 BEGIN SELECT RAISE(ABORT,'Incomplete placement receipt'); END;
-- @statement
CREATE TRIGGER production_records_no_update BEFORE UPDATE ON production_records BEGIN SELECT RAISE(ABORT,'Production records are immutable'); END;
-- @statement
CREATE TRIGGER production_records_no_delete BEFORE DELETE ON production_records BEGIN SELECT RAISE(ABORT,'Production records are immutable'); END;
-- @statement
CREATE TABLE task_summaries (
 task_id TEXT PRIMARY KEY, robot_id TEXT NOT NULL, status TEXT NOT NULL CHECK(status IN ('COMPLETED','CANCELED','FAILED')),
 task_version INTEGER NOT NULL CHECK(task_version>0),
 left_boxes INTEGER NOT NULL CHECK(left_boxes>=0), right_boxes INTEGER NOT NULL CHECK(right_boxes>=0),
 completed_boxes INTEGER NOT NULL CHECK(completed_boxes=left_boxes+right_boxes),
 target_boxes INTEGER NOT NULL CHECK(target_boxes>0 AND completed_boxes<=target_boxes),
 completed_pallets INTEGER NOT NULL CHECK(completed_pallets BETWEEN 0 AND 2),
 effective_run_ms INTEGER NOT NULL CHECK(effective_run_ms>=0), natural_elapsed_ms INTEGER NOT NULL CHECK(natural_elapsed_ms>=0),
 ended_at_ms INTEGER NOT NULL CHECK(ended_at_ms>=0), reason TEXT NOT NULL CHECK(length(CAST(reason AS BLOB))<=1024),
 FOREIGN KEY(task_id,robot_id) REFERENCES tasks(task_id,robot_id),
 CHECK(status<>'COMPLETED' OR completed_boxes=target_boxes)) STRICT;
-- @statement
CREATE TRIGGER task_summary_matches BEFORE INSERT ON task_summaries
 WHEN NOT EXISTS(SELECT 1 FROM tasks t JOIN task_pallets l ON l.task_id=t.task_id AND l.side='LEFT'
 JOIN task_pallets r ON r.task_id=t.task_id AND r.side='RIGHT'
 WHERE t.task_id=NEW.task_id AND t.robot_id=NEW.robot_id AND t.status=NEW.status AND t.version=NEW.task_version
 AND t.ended_at_ms=NEW.ended_at_ms AND t.reason=NEW.reason
 AND l.completed_boxes=NEW.left_boxes AND r.completed_boxes=NEW.right_boxes
 AND (l.target_layers*l.boxes_per_layer+r.target_layers*r.boxes_per_layer)=NEW.target_boxes
 AND (CASE WHEN l.enabled=1 AND l.completed_boxes=l.target_layers*l.boxes_per_layer THEN 1 ELSE 0 END
     +CASE WHEN r.enabled=1 AND r.completed_boxes=r.target_layers*r.boxes_per_layer THEN 1 ELSE 0 END)=NEW.completed_pallets
 AND coalesce((SELECT sum(duration_ms) FROM task_run_segments s WHERE s.task_id=t.task_id),0)=NEW.effective_run_ms
 AND CASE WHEN t.started_at_ms IS NULL THEN 0 ELSE max(0,t.ended_at_ms-t.started_at_ms) END=NEW.natural_elapsed_ms
 AND NOT EXISTS(SELECT 1 FROM task_run_segments s WHERE s.task_id=t.task_id AND s.ended_at_ms IS NULL))
 BEGIN SELECT RAISE(ABORT,'Terminal summary differs from committed task'); END;
-- @statement
INSERT INTO task_summaries
 SELECT t.task_id,t.robot_id,t.status,t.version,l.completed_boxes,r.completed_boxes,l.completed_boxes+r.completed_boxes,
 l.target_layers*l.boxes_per_layer+r.target_layers*r.boxes_per_layer,
 CASE WHEN l.enabled=1 AND l.completed_boxes=l.target_layers*l.boxes_per_layer THEN 1 ELSE 0 END
 +CASE WHEN r.enabled=1 AND r.completed_boxes=r.target_layers*r.boxes_per_layer THEN 1 ELSE 0 END,
 coalesce((SELECT sum(duration_ms) FROM task_run_segments s WHERE s.task_id=t.task_id),0),
 CASE WHEN t.started_at_ms IS NULL THEN 0 ELSE max(0,t.ended_at_ms-t.started_at_ms) END,t.ended_at_ms,t.reason
 FROM tasks t JOIN task_pallets l ON l.task_id=t.task_id AND l.side='LEFT'
 JOIN task_pallets r ON r.task_id=t.task_id AND r.side='RIGHT' WHERE t.status IN ('COMPLETED','CANCELED','FAILED');
-- @statement
CREATE TEMP TABLE task_summary_upgrade_check(valid INTEGER CHECK(valid=1));
-- @statement
INSERT INTO task_summary_upgrade_check SELECT CASE WHEN (SELECT count(*) FROM tasks WHERE status IN ('COMPLETED','CANCELED','FAILED'))=(SELECT count(*) FROM task_summaries) THEN 1 ELSE 0 END;
-- @statement
DROP TABLE task_summary_upgrade_check;
-- @statement
CREATE TRIGGER task_summaries_no_update BEFORE UPDATE ON task_summaries BEGIN SELECT RAISE(ABORT,'Task summaries are immutable'); END;
-- @statement
CREATE TRIGGER task_summaries_no_delete BEFORE DELETE ON task_summaries BEGIN SELECT RAISE(ABORT,'Task summaries are immutable'); END;
