-- Hearth & Home: the Front Door mat of three houses lay in the middle of the house, where nobody could reach it. Their door
-- hangs off-centre on the model itself, so the mat needs a place of its own (measured on the models): yards out from the
-- middle of the house, to the left, and up.
CREATE TABLE IF NOT EXISTS `housing_exterior_mat` (
  `gameobject_entry` INT UNSIGNED NOT NULL COMMENT 'the door piece',
  `mat_x` FLOAT NOT NULL,
  `mat_y` FLOAT NOT NULL,
  `mat_z` FLOAT NOT NULL,
  PRIMARY KEY (`gameobject_entry`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
DELETE FROM `housing_exterior_mat` WHERE `gameobject_entry` IN (9500192, 9500193, 9500196);
INSERT INTO `housing_exterior_mat` (`gameobject_entry`, `mat_x`, `mat_y`, `mat_z`) VALUES
(9500192, 18.6, 9.385, 1.69),  -- Autumnal Westfall Barn Facade
(9500193, 18.6, 9.385, 1.69),  -- Springtime Westfall Barn Facade
(9500196, 12.44, -2.81, 3.63); -- Spirited Grimtide Manse

-- the mat is what one clicks to go in, not the door behind it: say so
UPDATE `gameobject_template` SET `name` = 'Front Door (click the mat to enter)' WHERE `entry` = 9500198;
