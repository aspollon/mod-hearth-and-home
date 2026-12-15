-- Foundations: the retail housing platforms and the wooden staircases get their own catalog tab (category 11).
UPDATE `housing_decor_catalog` SET `category` = 11 WHERE `decor_id` BETWEEN 2099 AND 2118 OR `decor_id` IN (23709, 23710, 29278);
