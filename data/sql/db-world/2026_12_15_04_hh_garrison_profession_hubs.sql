-- Alliance profession buildings: the hub WMO is the finished, furnished building; the rank WMOs are its
-- construction stages (stone and shingle piles, planks). So the rank piece is the site, the hub every level.
UPDATE `hh_garrison_building` SET `go_a0` = `go_a1`, `go_a1` = `hub_a`, `go_a2` = `hub_a`, `go_a3` = `hub_a`, `hub_a` = 0
  WHERE `building` BETWEEN 21 AND 28 AND `hub_a` <> 0;
