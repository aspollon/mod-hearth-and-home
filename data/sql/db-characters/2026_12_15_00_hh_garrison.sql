-- Hearth & Home: garrison buildings on plots (the prop itself lives in hh_plot_prop; this is its build state).
CREATE TABLE IF NOT EXISTS `hh_garrison` (
  `prop` INT UNSIGNED NOT NULL,
  `ready_at` INT UNSIGNED NOT NULL DEFAULT 0,
  `node_day` INT UNSIGNED NOT NULL DEFAULT 0,
  PRIMARY KEY (`prop`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
