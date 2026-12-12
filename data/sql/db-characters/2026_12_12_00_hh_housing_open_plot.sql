-- Hearth & Home: the retail house on an open-world plot, and the last house a character was in.
-- The plot's exterior prop lives in hh_plot_prop; these rows keep the house interior bound to it across restarts,
-- so the plot window and the front door do not have to open the house once before they find it again.

CREATE TABLE IF NOT EXISTS `housing_open_plot` (
  `prop_id`  INT UNSIGNED NOT NULL COMMENT 'hh_plot_prop id of the retail house on the plot',
  `house_id` INT UNSIGNED NOT NULL COMMENT 'housing_house id',
  `updated_at` INT UNSIGNED NOT NULL DEFAULT 0,
  PRIMARY KEY (`prop_id`),
  KEY `house` (`house_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- The two catalogue rows whose retail art is gone (decor_id 29820 and 29999) can no longer be drawn. Remove their
-- placements so they do not linger as invisible rows; the account keeps the owned count in case the art returns.
DELETE FROM `housing_placed_decor` WHERE `decor_id` IN (29820, 29999);
UPDATE `housing_account_decor` SET `quantity_placed` = 0 WHERE `decor_id` IN (29820, 29999);

CREATE TABLE IF NOT EXISTS `housing_last_house` (
  `guid`       INT UNSIGNED NOT NULL,
  `house_id`   INT UNSIGNED NOT NULL,
  `updated_at` INT UNSIGNED NOT NULL DEFAULT 0,
  PRIMARY KEY (`guid`),
  KEY `house` (`house_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
