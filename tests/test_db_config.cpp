#include <doctest/doctest.h>

#include "atm/db_config.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>

using atm::DbConfig;

TEST_CASE("DbConfig reads key=value files and ignores comments") {
    const char* path = "atm_test_config.ini";
    {
        std::ofstream f(path);
        f << "# comment\n"
          << "db.host = db.example.local\n"
          << "db.port=3307\n"
          << "db.user=atm_app\n"
          << "db.password = s3cret=with=equals\n"
          << "db.name=bank\n"
          << "unknown.key=ignored\n";
    }
    DbConfig c;
    CHECK(c.loadFromFile(path));
    CHECK(c.host == "db.example.local");
    CHECK(c.port == 3307);
    CHECK(c.user == "atm_app");
    CHECK(c.password == "s3cret=with=equals");
    CHECK(c.database == "bank");
    CHECK(c.isComplete());
    std::remove(path);
}

TEST_CASE("DbConfig handles a missing file and bad ports") {
    DbConfig c;
    CHECK_FALSE(c.loadFromFile("does-not-exist.ini"));
    CHECK_FALSE(c.isComplete());  // no user yet

    const char* path = "atm_test_bad_port.ini";
    { std::ofstream(path) << "db.port=99999\n"; }
    CHECK_THROWS(c.loadFromFile(path));
    std::remove(path);
}

#ifndef _WIN32
TEST_CASE("environment variables override the file") {
    setenv("ATM_DB_HOST", "envhost", 1);
    setenv("ATM_DB_USER", "envuser", 1);
    DbConfig c;
    c.host = "filehost";
    c.loadFromEnvironment();
    CHECK(c.host == "envhost");
    CHECK(c.user == "envuser");
    unsetenv("ATM_DB_HOST");
    unsetenv("ATM_DB_USER");
}
#endif
