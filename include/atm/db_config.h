#pragma once

#include <string>

namespace atm {

/// MySQL connection settings. Never hard-coded: loaded from a gitignored
/// config file and/or environment variables (env wins).
struct DbConfig {
    std::string host = "127.0.0.1";
    unsigned int port = 3306;
    std::string user;
    std::string password;
    std::string database = "atm_db";

    /// Reads `key=value` lines (db.host, db.port, db.user, db.password,
    /// db.name). Missing file = no change. Returns true if the file existed.
    bool loadFromFile(const std::string& path);

    /// Applies ATM_DB_HOST, ATM_DB_PORT, ATM_DB_USER, ATM_DB_PASSWORD, ATM_DB_NAME.
    void loadFromEnvironment();

    bool isComplete() const { return !host.empty() && !user.empty() && !database.empty(); }
};

}  // namespace atm
