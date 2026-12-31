-- Custom: bot companions. A persistent bot owned by a player guild, keyed by character guid. A companion is active while
-- it is a member of guild_id; start_level is the level a companion made from scratch still has to be given, 0 when done.
CREATE TABLE IF NOT EXISTS `playerbots_companion` (
    `guid` INT UNSIGNED NOT NULL,
    `guild_id` INT UNSIGNED NOT NULL,
    `recruiter_guid` INT UNSIGNED NOT NULL,
    `start_level` TINYINT UNSIGNED NOT NULL DEFAULT 0,
    `recruited_at` TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    PRIMARY KEY (`guid`),
    KEY `idx_guild` (`guild_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='Bot companions of player guilds';
