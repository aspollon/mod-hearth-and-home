-- Hearth & Home: the Home map (2783) is an instance, and the core lets nobody into an instance map without a difficulty
-- row ("Normal difficulty mode is not available for Home"). Servers whose MapDifficulty.dbc lacks one got stuck at the door.
DELETE FROM `mapdifficulty_dbc` WHERE `ID` = 27830 OR (`MapID` = 2783 AND `Difficulty` = 0);
INSERT INTO `mapdifficulty_dbc` (`ID`, `MapID`, `Difficulty`, `Message_Lang_Mask`, `RaidDuration`, `MaxPlayers`)
VALUES (27830, 2783, 0, 16712190, 0, 40);
