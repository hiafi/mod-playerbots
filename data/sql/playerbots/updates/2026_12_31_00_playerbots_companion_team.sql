-- Custom: bot companions. The spec and role a companion had when it was last online, for the roster window
-- (spec_tab: talent tab 0-2, 255 unknown; role: 0 unknown, 1 tank, 2 healer, 3 damage).
ALTER TABLE `playerbots_companion`
    ADD COLUMN `spec_tab` TINYINT UNSIGNED NOT NULL DEFAULT 255 AFTER `start_level`,
    ADD COLUMN `role` TINYINT UNSIGNED NOT NULL DEFAULT 0 AFTER `spec_tab`;

-- Custom: bot companions. Saved raid teams, shared by the whole guild.
CREATE TABLE IF NOT EXISTS `playerbots_companion_team` (
    `id` INT UNSIGNED NOT NULL,
    `guild_id` INT UNSIGNED NOT NULL,
    `name` VARCHAR(64) NOT NULL,
    PRIMARY KEY (`id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='Raid teams of bot companions';

CREATE TABLE IF NOT EXISTS `playerbots_companion_team_member` (
    `team_id` INT UNSIGNED NOT NULL,
    `guid` INT UNSIGNED NOT NULL,
    PRIMARY KEY (`team_id`, `guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='Members of the bot companion raid teams';
