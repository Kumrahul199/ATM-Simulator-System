-- ATM Simulator schema (MySQL 8+).
-- Money is stored as integer paise (BIGINT) to avoid floating-point errors.
-- PINs are never stored: only PBKDF2-HMAC-SHA256 salted hashes.

CREATE DATABASE IF NOT EXISTS atm_db
  CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci;
USE atm_db;

DROP TABLE IF EXISTS transactions;
DROP TABLE IF EXISTS accounts;

CREATE TABLE accounts (
  id               INT UNSIGNED  NOT NULL AUTO_INCREMENT,
  card_number      VARCHAR(19)   NOT NULL,
  holder_name      VARCHAR(100)  NOT NULL,
  pin_hash         VARCHAR(255)  NOT NULL,   -- pbkdf2_sha256$<iter>$<salt>$<hash>
  balance_paise    BIGINT        NOT NULL DEFAULT 0,
  failed_attempts  TINYINT UNSIGNED NOT NULL DEFAULT 0,
  is_locked        BOOLEAN       NOT NULL DEFAULT FALSE,
  created_at       DATETIME      NOT NULL DEFAULT CURRENT_TIMESTAMP,
  updated_at       DATETIME      NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
  PRIMARY KEY (id),
  UNIQUE KEY uq_accounts_card (card_number),
  CONSTRAINT chk_balance_non_negative CHECK (balance_paise >= 0)
) ENGINE = InnoDB;

CREATE TABLE transactions (
  id                   BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
  account_id           INT UNSIGNED    NOT NULL,
  type                 ENUM('DEPOSIT', 'WITHDRAWAL') NOT NULL,
  amount_paise         BIGINT          NOT NULL,
  balance_after_paise  BIGINT          NOT NULL,
  created_at           DATETIME        NOT NULL DEFAULT CURRENT_TIMESTAMP,
  PRIMARY KEY (id),
  KEY idx_txn_account_time (account_id, created_at),
  CONSTRAINT fk_txn_account FOREIGN KEY (account_id) REFERENCES accounts (id),
  CONSTRAINT chk_amount_positive CHECK (amount_paise > 0)
) ENGINE = InnoDB;
