-- Hearth & Home: decor inside houses follows the interiors away from map 35's prison (see the db-world update of the
-- same date). Only rows still near the old spot move, so running this twice changes nothing.
UPDATE `housing_placed_decor` SET
  `pos_x` = `pos_x` - 999.09, `pos_y` = `pos_y` - 1040.57, `pos_z` = `pos_z` + 94.23
WHERE `room_id` IS NOT NULL AND `pos_x` BETWEEN -300 AND 300 AND `pos_y` BETWEEN -300 AND 300;
