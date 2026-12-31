-- Custom: bot companions. Items above the item level cap that a player gave to a companion, which it may therefore wear.
CREATE TABLE IF NOT EXISTS `playerbots_companion_item` (
    `item_guid` INT UNSIGNED NOT NULL,
    `owner_guid` INT UNSIGNED NOT NULL,
    `item_entry` INT UNSIGNED NOT NULL,
    PRIMARY KEY (`item_guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='High item level gear players gave to bot companions';
