-- @statement
DROP TRIGGER task_pallet_target_immutable;
-- @statement
CREATE TRIGGER task_pallet_target_immutable BEFORE UPDATE OF task_id,side,enabled,target_layers,boxes_per_layer ON task_pallets
 WHEN NEW.task_id IS NOT OLD.task_id OR NEW.side IS NOT OLD.side OR NEW.enabled IS NOT OLD.enabled
 OR NEW.target_layers IS NOT OLD.target_layers OR NEW.boxes_per_layer IS NOT OLD.boxes_per_layer
 BEGIN SELECT RAISE(ABORT,'Pallet targets are immutable'); END;
-- @statement
INSERT INTO bootstrap_settings(key,value) VALUES('tasks_revision','0');
-- @statement
CREATE TRIGGER tasks_revision_insert AFTER INSERT ON tasks BEGIN
 SELECT CASE WHEN NOT EXISTS(SELECT 1 FROM bootstrap_settings WHERE key='tasks_revision'
  AND value=CAST(CAST(value AS INTEGER) AS TEXT) AND CAST(value AS INTEGER)>=0 AND CAST(value AS INTEGER)<9223372036854775807)
  THEN RAISE(ABORT,'Invalid task catalog revision') END;
 UPDATE bootstrap_settings SET value=CAST(CAST(value AS INTEGER)+1 AS TEXT) WHERE key='tasks_revision';
END;
-- @statement
CREATE TRIGGER tasks_revision_update AFTER UPDATE ON tasks BEGIN
 SELECT CASE WHEN NOT EXISTS(SELECT 1 FROM bootstrap_settings WHERE key='tasks_revision'
  AND value=CAST(CAST(value AS INTEGER) AS TEXT) AND CAST(value AS INTEGER)>=0 AND CAST(value AS INTEGER)<9223372036854775807)
  THEN RAISE(ABORT,'Invalid task catalog revision') END;
 UPDATE bootstrap_settings SET value=CAST(CAST(value AS INTEGER)+1 AS TEXT) WHERE key='tasks_revision';
END;
-- @statement
CREATE TRIGGER tasks_revision_delete AFTER DELETE ON tasks BEGIN
 SELECT CASE WHEN NOT EXISTS(SELECT 1 FROM bootstrap_settings WHERE key='tasks_revision'
  AND value=CAST(CAST(value AS INTEGER) AS TEXT) AND CAST(value AS INTEGER)>=0 AND CAST(value AS INTEGER)<9223372036854775807)
  THEN RAISE(ABORT,'Invalid task catalog revision') END;
 UPDATE bootstrap_settings SET value=CAST(CAST(value AS INTEGER)+1 AS TEXT) WHERE key='tasks_revision';
END;
-- @statement
CREATE TRIGGER task_pallets_revision_insert AFTER INSERT ON task_pallets BEGIN
 SELECT CASE WHEN NOT EXISTS(SELECT 1 FROM bootstrap_settings WHERE key='tasks_revision'
  AND value=CAST(CAST(value AS INTEGER) AS TEXT) AND CAST(value AS INTEGER)>=0 AND CAST(value AS INTEGER)<9223372036854775807)
  THEN RAISE(ABORT,'Invalid task catalog revision') END;
 UPDATE bootstrap_settings SET value=CAST(CAST(value AS INTEGER)+1 AS TEXT) WHERE key='tasks_revision';
END;
-- @statement
CREATE TRIGGER task_pallets_revision_update AFTER UPDATE ON task_pallets BEGIN
 SELECT CASE WHEN NOT EXISTS(SELECT 1 FROM bootstrap_settings WHERE key='tasks_revision'
  AND value=CAST(CAST(value AS INTEGER) AS TEXT) AND CAST(value AS INTEGER)>=0 AND CAST(value AS INTEGER)<9223372036854775807)
  THEN RAISE(ABORT,'Invalid task catalog revision') END;
 UPDATE bootstrap_settings SET value=CAST(CAST(value AS INTEGER)+1 AS TEXT) WHERE key='tasks_revision';
END;
-- @statement
CREATE TRIGGER task_pallets_revision_delete AFTER DELETE ON task_pallets BEGIN
 SELECT CASE WHEN NOT EXISTS(SELECT 1 FROM bootstrap_settings WHERE key='tasks_revision'
  AND value=CAST(CAST(value AS INTEGER) AS TEXT) AND CAST(value AS INTEGER)>=0 AND CAST(value AS INTEGER)<9223372036854775807)
  THEN RAISE(ABORT,'Invalid task catalog revision') END;
 UPDATE bootstrap_settings SET value=CAST(CAST(value AS INTEGER)+1 AS TEXT) WHERE key='tasks_revision';
END;
-- @statement
CREATE TRIGGER task_run_segments_revision_insert AFTER INSERT ON task_run_segments BEGIN
 SELECT CASE WHEN NOT EXISTS(SELECT 1 FROM bootstrap_settings WHERE key='tasks_revision'
  AND value=CAST(CAST(value AS INTEGER) AS TEXT) AND CAST(value AS INTEGER)>=0 AND CAST(value AS INTEGER)<9223372036854775807)
  THEN RAISE(ABORT,'Invalid task catalog revision') END;
 UPDATE bootstrap_settings SET value=CAST(CAST(value AS INTEGER)+1 AS TEXT) WHERE key='tasks_revision';
END;
-- @statement
CREATE TRIGGER task_run_segments_revision_update AFTER UPDATE ON task_run_segments BEGIN
 SELECT CASE WHEN NOT EXISTS(SELECT 1 FROM bootstrap_settings WHERE key='tasks_revision'
  AND value=CAST(CAST(value AS INTEGER) AS TEXT) AND CAST(value AS INTEGER)>=0 AND CAST(value AS INTEGER)<9223372036854775807)
  THEN RAISE(ABORT,'Invalid task catalog revision') END;
 UPDATE bootstrap_settings SET value=CAST(CAST(value AS INTEGER)+1 AS TEXT) WHERE key='tasks_revision';
END;
-- @statement
CREATE TRIGGER task_run_segments_revision_delete AFTER DELETE ON task_run_segments BEGIN
 SELECT CASE WHEN NOT EXISTS(SELECT 1 FROM bootstrap_settings WHERE key='tasks_revision'
  AND value=CAST(CAST(value AS INTEGER) AS TEXT) AND CAST(value AS INTEGER)>=0 AND CAST(value AS INTEGER)<9223372036854775807)
  THEN RAISE(ABORT,'Invalid task catalog revision') END;
 UPDATE bootstrap_settings SET value=CAST(CAST(value AS INTEGER)+1 AS TEXT) WHERE key='tasks_revision';
END;
