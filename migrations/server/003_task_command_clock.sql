-- @statement
ALTER TABLE task_run_segments ADD COLUMN boot_id TEXT NOT NULL DEFAULT '' CHECK(length(boot_id)<=128);
-- @statement
ALTER TABLE task_run_segments ADD COLUMN started_steady_ms INTEGER CHECK(started_steady_ms IS NULL OR (started_steady_ms>=0 AND length(boot_id)>0));
-- @statement
CREATE INDEX run_segments_task ON task_run_segments(task_id);
-- @statement
CREATE TRIGGER run_segment_clock_required BEFORE INSERT ON task_run_segments
 WHEN NEW.ended_at_ms IS NULL AND (NEW.boot_id='' OR NEW.started_steady_ms IS NULL)
 BEGIN SELECT RAISE(ABORT,'Open run segment requires process clock'); END;
-- @statement
CREATE TRIGGER run_segment_anchor_immutable BEFORE UPDATE OF segment_id,task_id,started_at_ms,boot_id,started_steady_ms ON task_run_segments
 WHEN NEW.segment_id IS NOT OLD.segment_id OR NEW.task_id IS NOT OLD.task_id OR NEW.started_at_ms IS NOT OLD.started_at_ms
 OR NEW.boot_id IS NOT OLD.boot_id OR NEW.started_steady_ms IS NOT OLD.started_steady_ms
 BEGIN SELECT RAISE(ABORT,'Run segment clock anchor is immutable'); END;
