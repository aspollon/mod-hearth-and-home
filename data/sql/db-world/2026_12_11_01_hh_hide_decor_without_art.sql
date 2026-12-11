-- Retail no longer ships these models (neither the pinned build nor today's has them): they would only show a cube.
UPDATE `housing_decor_catalog` SET `enabled` = 0 WHERE `model_fdid` IN (8270405, 8294024);
