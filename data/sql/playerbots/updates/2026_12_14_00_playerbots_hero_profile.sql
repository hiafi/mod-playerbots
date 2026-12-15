-- Custom: Classless Hero HC10. The profile class a Hero (class 10) bot plays as, keyed by character guid.
CREATE TABLE IF NOT EXISTS `playerbots_hero_profile` (
    `guid` INT UNSIGNED NOT NULL,
    `profile_class` TINYINT UNSIGNED NOT NULL,
    PRIMARY KEY (`guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='Classless Hero bot profile class';
