-- Hearth & Home: house interiors move away from map 35's prison. Its walls and ceilings stood inside the rooms as
-- invisible collision (stairs that stop halfway, doorways you can't walk back through) and caught anyone who fell.
-- Same room box as Esteria's (-1000, -1000, 100), on map 35 where nothing else is. The characters update moves the
-- decor already placed inside houses by the same offset.
UPDATE `housing_room_template` SET
  `entry_x` = -1000.0, `entry_y` = -1000.0, `entry_z` = 100.5,
  `min_x` = -1011.0, `min_y` = -1011.0, `min_z` = 100.0,
  `max_x` = -989.0, `max_y` = -989.0, `max_z` = 111.5
WHERE `room_template_id` = 1 AND `map_id` = 35;
