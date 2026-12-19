-- Hearth & Home: Esteria's world homes (EsteriaWoW 55839b9, fc9fa9c). House styles say whether they stand on a
-- foundation and which tab of the style browser they belong to. Added only when missing.
SET @has = (SELECT COUNT(*) FROM information_schema.columns WHERE table_schema = DATABASE()
  AND table_name = 'housing_exterior_style' AND column_name = 'foundation');
SET @sql = IF(@has = 0, 'ALTER TABLE `housing_exterior_style` ADD COLUMN `foundation` TINYINT UNSIGNED NOT NULL DEFAULT 1, ADD COLUMN `category` VARCHAR(32) NOT NULL DEFAULT ''Vanilla''', 'DO 0');
PREPARE stmt FROM @sql;
EXECUTE stmt;
DEALLOCATE PREPARE stmt;
