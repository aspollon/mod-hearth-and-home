-- Hearth & Home: house interiors move to a map of their own, 2783 "Home" (Esteria's Home Interior id): empty, no
-- terrain and nothing else on it, so no wall or ceiling of another map stands inside the rooms. The client gets the
-- same map from AFK Realm's client patch (a Map.dbc row and an empty HomeInterior.wdt). Rooms keep their place.
DELETE FROM `map_dbc` WHERE `ID` = 2783;
INSERT INTO `map_dbc` (`ID`, `Directory`, `InstanceType`, `Flags`, `PVP`, `MapName_Lang_enUS`, `MapName_Lang_frFR`,
  `MapName_Lang_deDE`, `MapName_Lang_esES`, `MapName_Lang_esMX`, `MapName_Lang_ruRU`, `MapName_Lang_Mask`, `AreaTableID`,
  `LoadingScreenID`, `MinimapIconScale`, `CorpseMapID`, `CorpseX`, `CorpseY`, `TimeOfDayOverride`, `ExpansionID`,
  `RaidOffset`, `MaxPlayers`)
VALUES (2783, 'HomeInterior', 1, 0, 0, 'Home', 'Home', 'Home', 'Home', 'Home', 'Home', 16712190, 0, 0, 1, -1, 0, 0, -1, 0, 0, 40);
DELETE FROM `instance_template` WHERE `map` = 2783;
INSERT INTO `instance_template` (`map`, `parent`, `script`, `allowMount`) VALUES (2783, 0, '', 0);
UPDATE `housing_room_template` SET `map_id` = 2783 WHERE `map_id` = 35;
