-- Hearth & Home: whoever logged out inside a house on the old interior spot of map 35 wakes at his home bind instead
-- (the houses now stand on map 2783).
UPDATE `characters` c JOIN `character_homebind` h ON h.`guid` = c.`guid`
SET c.`map` = h.`mapId`, c.`zone` = h.`zoneId`, c.`position_x` = h.`posX`, c.`position_y` = h.`posY`, c.`position_z` = h.`posZ`,
    c.`instance_id` = 0
WHERE c.`map` = 35 AND c.`position_x` BETWEEN -1100 AND -900 AND c.`position_y` BETWEEN -1100 AND -900;
