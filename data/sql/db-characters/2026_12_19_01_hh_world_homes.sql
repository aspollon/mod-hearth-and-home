-- Hearth & Home: Esteria's world homes and apartments (EsteriaWoW 55839b9).
-- World homes (HousingWorldHome.inc): an account's one house in the open world and its upkeep. Its look lives in
-- housing_plot_style/fixture/spot under neighborhood_id 0x80000000 | account_id, plot 0.
CREATE TABLE IF NOT EXISTS `housing_world_home` (
  `account_id` INT UNSIGNED NOT NULL,
  `house_id`   INT UNSIGNED NOT NULL,
  `state`      TINYINT UNSIGNED NOT NULL DEFAULT 0 COMMENT '0 standing, 1 locked (upkeep owed), 2 packed up',
  `map_id`     SMALLINT UNSIGNED NOT NULL DEFAULT 0,
  `zone_id`    INT UNSIGNED NOT NULL DEFAULT 0,
  `pos_x`      FLOAT NOT NULL DEFAULT 0,
  `pos_y`      FLOAT NOT NULL DEFAULT 0,
  `pos_z`      FLOAT NOT NULL DEFAULT 0,
  `yaw`        FLOAT NOT NULL DEFAULT 0,
  `stand_x`    FLOAT NOT NULL DEFAULT 0 COMMENT 'where the owner stood placing it; the front door faces it',
  `stand_y`    FLOAT NOT NULL DEFAULT 0,
  `coffer`     BIGINT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'copper prepaid for upkeep',
  `owed`       BIGINT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'copper of unpaid upkeep',
  `due_at`     INT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'unix time the next week is charged',
  `owed_weeks` INT UNSIGNED NOT NULL DEFAULT 0,
  `cond`       TINYINT UNSIGNED NOT NULL DEFAULT 100 COMMENT 'condition 0-100, refilled with materials',
  `warned`     TINYINT UNSIGNED NOT NULL DEFAULT 0,
  `skirt`      TINYINT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'foundation skirt style (client Extensions/Foundation)',
  PRIMARY KEY (`account_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
-- the skirt style arrived after world homes; added only when missing
SET @has_skirt = (SELECT COUNT(*) FROM information_schema.columns WHERE table_schema = DATABASE()
  AND table_name = 'housing_world_home' AND column_name = 'skirt');
SET @add_skirt = IF(@has_skirt = 0, 'ALTER TABLE `housing_world_home` ADD COLUMN `skirt` TINYINT UNSIGNED NOT NULL DEFAULT 0', 'DO 0');
PREPARE add_skirt FROM @add_skirt;
EXECUTE add_skirt;
DEALLOCATE PREPARE add_skirt;
-- When the realm last charged upkeep: on startup, due dates move forward by the downtime.
CREATE TABLE IF NOT EXISTS `housing_world_clock` (
  `id`        TINYINT UNSIGNED NOT NULL,
  `last_tick` INT UNSIGNED NOT NULL DEFAULT 0,
  PRIMARY KEY (`id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
-- Apartment buildings a GM placed (.apartment add): a house style standing in the open world, its units rented at its door.
CREATE TABLE IF NOT EXISTS `housing_apartment_building` (
  `building_id` INT UNSIGNED NOT NULL,
  `map_id`      SMALLINT UNSIGNED NOT NULL,
  `zone_id`     INT UNSIGNED NOT NULL DEFAULT 0,
  `pos_x` FLOAT NOT NULL, `pos_y` FLOAT NOT NULL, `pos_z` FLOAT NOT NULL,
  `yaw`         FLOAT NOT NULL COMMENT 'its front door faces this way',
  `units`       TINYINT UNSIGNED NOT NULL DEFAULT 12,
  `style`       INT UNSIGNED NOT NULL COMMENT 'housing_exterior_style',
  `skirt`       TINYINT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'foundation skirt style, as housing_world_home.skirt',
  PRIMARY KEY (`building_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
SET @has_askirt = (SELECT COUNT(*) FROM information_schema.columns WHERE table_schema = DATABASE()
  AND table_name = 'housing_apartment_building' AND column_name = 'skirt');
SET @add_askirt = IF(@has_askirt = 0, 'ALTER TABLE `housing_apartment_building` ADD COLUMN `skirt` TINYINT UNSIGNED NOT NULL DEFAULT 0', 'DO 0');
PREPARE add_askirt FROM @add_askirt;
EXECUTE add_askirt;
DEALLOCATE PREPARE add_askirt;
-- A rented unit: the account's world home (housing_world_home) lives in this building instead of standing on its own.
CREATE TABLE IF NOT EXISTS `housing_apartment_unit` (
  `account_id`  INT UNSIGNED NOT NULL,
  `building_id` INT UNSIGNED NOT NULL,
  `unit`        TINYINT UNSIGNED NOT NULL,
  PRIMARY KEY (`account_id`),
  UNIQUE KEY `building_unit` (`building_id`, `unit`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
