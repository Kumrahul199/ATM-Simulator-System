# ATM Simulator System

A terminal-based ATM built in **modern C++ (C++17)** with an **object-oriented design** and a
**MySQL** backend. Customers log in with a card number and PIN, then check their balance,
withdraw and deposit cash, view a mini statement and change their PIN. Every balance change is
logged as a transaction.

![C++17](https://img.shields.io/badge/C%2B%2B-17-blue) ![MySQL](https://img.shields.io/badge/MySQL-8-orange) ![CMake](https://img.shields.io/badge/build-CMake-green) ![License: MIT](https://img.shields.io/badge/license-MIT-lightgrey)

## Features

| Area | What it does |
|---|---|
| **PIN authentication** | 4-digit PIN, masked with `*` while typing. PINs are stored only as **salted PBKDF2-HMAC-SHA256 hashes** (random 16-byte salt, 50,000 iterations) and compared in constant time. |
| **Card lockout** | The card is blocked after **3 wrong PINs** (wrong PINs during *Change PIN* count too). The counter is stored in the database, so it holds across sessions. |
| **Balance inquiry** | Shows the live balance from the database. |
| **Cash withdrawal** | Amounts must be multiples of **Rs. 100**, covered by the balance, and within a **Rs. 20,000 daily limit**. |
| **Cash deposit** | Any positive amount up to Rs. 2,00,000 per transaction. |
| **Transaction history** | Mini statement of the last 5 transactions, newest first. |
| **Change PIN** | Re-hashes with a fresh salt. |
| **MySQL storage** | Prepared statements only (no SQL injection). Each withdrawal or deposit and its log row are written in **one SQL transaction** with the account row locked (`SELECT ... FOR UPDATE`). |
| **Demo mode** | `--demo` runs on an in-memory bank, so the app works without MySQL. |
| **Tests and CI** | 36 unit tests (doctest) and MySQL integration tests, run by GitHub Actions on Linux and macOS. |

## Class design

```mermaid
classDiagram
    class Account {
        -int id
        -string cardNumber
        -string holderName
        -string pinHash
        -Paise balance
        -int failedAttempts
        -bool locked
        +maskedCardNumber() string
    }
    class Transaction {
        -long id
        -int accountId
        -Type type
        -Paise amount
        -Paise balanceAfter
        -time_point timestamp
        +toStatementLine() string
    }
    class ATM {
        -Database& db
        -AtmPolicy policy
        -optional~int~ session
        +login(card, pin) LoginResult
        +logout()
        +balanceInquiry() OperationResult
        +withdraw(amount) OperationResult
        +deposit(amount) OperationResult
        +miniStatement() vector~Transaction~
        +changePin(old, new) OperationResult
    }
    class Database {
        <<interface>>
        +findAccountByCard(card)
        +registerFailedLogin(id, max)
        +deposit(id, amount)
        +withdraw(id, amount, dailyLimit)
        +recentTransactions(id, limit)
    }
    class MySqlDatabase
    class InMemoryDatabase
    class ConsoleUI
    class PinHasher {
        +hash(pin)$ string
        +verify(pin, hash)$ bool
    }

    ConsoleUI --> ATM : drives
    ATM --> Database : uses
    ATM ..> PinHasher : verifies PINs
    Database <|.. MySqlDatabase
    Database <|.. InMemoryDatabase
    Database ..> Account : returns
    Database ..> Transaction : logs
```

- **`Account`** holds the user's details and security state (`include/atm/account.h`).
- **`Transaction`** is one logged deposit or withdrawal (`include/atm/transaction.h`).
- **`ATM`** holds the session and business rules: PIN checks, lockout, denominations, limits (`include/atm/atm.h`).
- **`Database`** is an abstract repository. `MySqlDatabase` is the production implementation; `InMemoryDatabase` powers demo mode and the unit tests. Because `ATM` depends only on the interface (dependency inversion), the same logic runs on both.
- **`ConsoleUI`** is the text menu. It reads from any `std::istream`, so tests can script whole sessions.
- **`PinHasher`** implements SHA-256, HMAC and PBKDF2 from scratch, checked against the published test vectors.

Money is held as integer **paise** (`int64_t`) everywhere, in C++ and in MySQL, so balances never suffer floating-point rounding.

```
atm-simulator/
├── include/atm/        headers: account, transaction, atm, database, mysql_database, ...
├── src/                implementations + main.cpp
├── tests/              doctest unit tests + MySQL integration tests
├── sql/schema.sql      tables: accounts, transactions
├── sql/seed.sql        demo accounts (hashed PINs)
├── config.example      template for the gitignored config.ini
└── .github/workflows/  CI: build + tests on Ubuntu/macOS, MySQL integration job
```

## Getting started

### Prerequisites

- A C++17 compiler (Clang 10+, GCC 9+, MSVC 2019+) and CMake 3.16+
- *(optional)* the MySQL client library and a MySQL 8 server, for the database backend

macOS (Homebrew):

```bash
brew install cmake mysql
```

`mysql` gives you both the server and `libmysqlclient`. If you only need to build against a
remote server, `brew install mysql-client` is enough.

Ubuntu / Debian:

```bash
sudo apt install build-essential cmake libmysqlclient-dev mysql-server
```

### Build and test

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

CMake detects `libmysqlclient` automatically. If it isn't found, only the demo backend is
built. To choose explicitly, pass `-DATM_WITH_MYSQL=ON` or `-DATM_WITH_MYSQL=OFF`. The first
configure downloads the single-header [doctest](https://github.com/doctest/doctest) (pinned
version, SHA-256 verified).

### Run in demo mode (no database)

```bash
./build/atm --demo
```

### Run with MySQL

1. Start MySQL and create the schema and demo data:

   ```bash
   brew services start mysql          # macOS; on Linux: sudo systemctl start mysql
   mysql -u root < sql/schema.sql
   mysql -u root < sql/seed.sql
   ```

2. Create a least-privilege user for the app (choose your own password):

   ```sql
   CREATE USER 'atm_app'@'localhost' IDENTIFIED BY 'choose-a-strong-password';
   GRANT SELECT, INSERT, UPDATE ON atm_db.* TO 'atm_app'@'localhost';
   ```

3. Configure the connection. Use **either** a config file:

   ```bash
   cp config.example config.ini       # config.ini is gitignored
   # edit config.ini and set db.user / db.password
   ```

   **or** environment variables, which override the file:

   ```bash
   export ATM_DB_USER=atm_app ATM_DB_PASSWORD='choose-a-strong-password'
   # optional: ATM_DB_HOST (127.0.0.1), ATM_DB_PORT (3306), ATM_DB_NAME (atm_db)
   ```

4. Run:

   ```bash
   ./build/atm --mysql                # or: ./build/atm --config path/to/config.ini
   ```

To run the MySQL integration tests, set the `ATM_DB_*` variables and run `ctest`. Without
`ATM_DB_USER` they are skipped. The tests create and remove their own test account (card
`4999000000000001`), so the app user needs `DELETE` permission for them.

To add your own accounts, generate a PIN hash with `./build/atm --hash-pin 4826` and insert it
into `accounts.pin_hash`.

## Demo credentials

These are seeded by `sql/seed.sql` and built into `--demo` mode. They are **for demonstration only**.

| Card number | PIN | Holder | Opening balance |
|---|---|---|---|
| 4111 1111 1111 1111 | 1234 | Asha Verma | Rs. 25,000.00 |
| 4222 2222 2222 2222 | 4321 | Rohan Mehta | Rs. 8,500.00 |
| 4333 3333 3333 3333 | 2468 | Priya Nair | Rs. 1,20,000.00 |

## Sample session

```
$ ./build/atm --demo
[demo mode] Using the in-memory bank. Demo cards:
  4111 1111 1111 1111  PIN 1234  (Asha Verma)
  4222 2222 2222 2222  PIN 4321  (Rohan Mehta)
  4333 3333 3333 3333  PIN 2468  (Priya Nair)

==============================================
       Welcome to CLI Bank ATM
==============================================
Enter card number (or 'q' to quit): 4111 1111 1111 1111
Enter 4-digit PIN: ****

Login successful. Welcome, Asha Verma!

----------------- MAIN MENU ------------------
  1. Balance inquiry
  2. Cash withdrawal
  3. Cash deposit
  4. Mini statement
  5. Change PIN
  6. Logout
Select an option: 2
Remaining daily withdrawal limit: Rs. 20,000.00
Enter amount to withdraw (multiples of 100): Rs. 2000
Please collect your cash: Rs. 2,000.00
New balance: Rs. 23,000.00

Select an option: 2
Remaining daily withdrawal limit: Rs. 18,000.00
Enter amount to withdraw (multiples of 100): Rs. 150
Amount must be a multiple of Rs. 100.

Select an option: 3
Enter amount to deposit: Rs. 5000
Deposited Rs. 5,000.00. New balance: Rs. 28,000.00

Select an option: 4

--------------- MINI STATEMENT ---------------
Card: XXXX XXXX XXXX 1111   Asha Verma
2026-12-22 11:56:47  DEPOSIT        +Rs. 5,000.00   bal Rs. 28,000.00
2026-12-22 11:56:47  WITHDRAWAL     -Rs. 2,000.00   bal Rs. 23,000.00
Available balance: Rs. 28,000.00

Select an option: 6
You have been logged out. Please take your card.

Enter card number (or 'q' to quit): 4222 2222 2222 2222
Enter 4-digit PIN: ****
Incorrect PIN. 2 attempts left before the card is blocked.
...
Enter 4-digit PIN: ****
This card has been blocked after 3 incorrect PIN attempts. Please contact your branch.
```

*(The menu is shown before every prompt; it is trimmed here.)*

## Security notes

- **No plain PINs anywhere.** Only `pbkdf2_sha256$<iterations>$<salt>$<hash>` is stored, and the PIN is checked by re-deriving the hash and comparing it in constant time.
- **SQL injection.** Every query with user input is a server-side prepared statement with bound parameters. An integration test sends `' OR '1'='1` as a card number to check this.
- **Atomic money movement.** The balance check, balance update and transaction-log insert happen in one InnoDB transaction while the account row is locked, so two sessions can't spend the same money. Any error rolls back.
- **Secrets stay out of git.** Credentials come from `config.ini` (gitignored) or environment variables; only `config.example` is committed.
- **Database constraints** back up the application rules: a unique card number, `CHECK (balance_paise >= 0)` and `CHECK (amount_paise > 0)`.

This is a learning and portfolio project, not banking software. A real ATM would also need
hardware security modules, encrypted PIN blocks, audit logging and network-level protections.

## Showcase page

`website/index.html` is a single-file project page: features, the class diagram and a replay
of a recorded terminal session. To host it on Vercel, import the repository and set the
**Root Directory** to `website` (no build step needed).

## License

[MIT](LICENSE)
