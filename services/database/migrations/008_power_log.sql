-- Power logger (lab test): the gateway's INA219 measures the sensor node's supply
-- (low-pass filtered) and publishes one summary per period (1 min) on
-- carboncrops/gw/<gw>/power. services/api/app/mqtt_bridge.py stores each one here.
--
-- Runs after the schema and the earlier migrations (see docker-compose.yml).
-- On an existing database, run it once by hand:
--   docker compose exec -T db mysql -ucarboncrops -pcarboncrops carboncrops < services/database/migrations/008_power_log.sql
--
-- Export for the report (tab-separated, opens in Excel):
--   docker compose exec -T db mysql -ucarboncrops -pcarboncrops carboncrops -B -e "SELECT * FROM power_log ORDER BY period_end" > power_log.tsv

CREATE TABLE IF NOT EXISTS `power_log` (
  `id` bigint unsigned NOT NULL AUTO_INCREMENT,
  `gateway_id` varchar(32) COLLATE utf8mb4_unicode_ci NOT NULL,
  `boot_id` int unsigned NOT NULL COMMENT 'random id per gateway start',
  `period_idx` int unsigned NOT NULL COMMENT 'summary number since that start',
  `period_end` datetime NOT NULL COMMENT 'local time (UTC+7), worked out from age_s',
  `voltage_v` double NOT NULL COMMENT 'filtered supply voltage, average over the period',
  `current_ma` double NOT NULL COMMENT 'filtered current, average over the period',
  `total_mah` double NOT NULL COMMENT 'charge since the gateway started (resets on restart)',
  `received_at` datetime NOT NULL DEFAULT CURRENT_TIMESTAMP,
  PRIMARY KEY (`id`),
  UNIQUE KEY `uq_power_period` (`gateway_id`, `boot_id`, `period_idx`),
  KEY `idx_power_end` (`period_end`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
