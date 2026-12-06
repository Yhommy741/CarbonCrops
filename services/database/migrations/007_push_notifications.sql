-- Notifications go to the web app (PWA) as Web Push instead of LINE.
--   push_subscriptions  one row per browser/phone that allowed notifications
--   devices.*_alerted   an alert is sent once, then not again until the value recovers
--
-- Runs after the schema and the earlier migrations (see docker-compose.yml).
-- On an existing database, run it once by hand:
--   docker compose exec -T db mysql -ucarboncrops -pcarboncrops carboncrops < services/database/migrations/007_push_notifications.sql

ALTER TABLE `notifications`
  MODIFY `channel` enum('line','push') COLLATE utf8mb4_unicode_ci NOT NULL DEFAULT 'push';

CREATE TABLE `push_subscriptions` (
  `subscription_id` char(36) COLLATE utf8mb4_unicode_ci NOT NULL DEFAULT (uuid()),
  `user_id` char(36) COLLATE utf8mb4_unicode_ci NOT NULL,
  `endpoint` varchar(700) COLLATE utf8mb4_unicode_ci NOT NULL,
  `p256dh` varchar(255) COLLATE utf8mb4_unicode_ci NOT NULL,
  `auth` varchar(255) COLLATE utf8mb4_unicode_ci NOT NULL,
  `created_at` datetime NOT NULL DEFAULT CURRENT_TIMESTAMP,
  PRIMARY KEY (`subscription_id`),
  UNIQUE KEY `uq_push_endpoint` (`endpoint`),
  KEY `idx_push_user` (`user_id`),
  CONSTRAINT `fk_push_user` FOREIGN KEY (`user_id`) REFERENCES `users` (`user_id`) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

ALTER TABLE `devices`
  ADD COLUMN `low_battery_alerted` tinyint(1) NOT NULL DEFAULT 0 AFTER `battery_pct`,
  ADD COLUMN `low_water_alerted` tinyint(1) NOT NULL DEFAULT 0 AFTER `low_battery_alerted`;
