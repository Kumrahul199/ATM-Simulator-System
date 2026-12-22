#include "atm/atm.h"
#include "atm/console_ui.h"
#include "atm/db_config.h"
#include "atm/in_memory_database.h"
#include "atm/pin_hasher.h"

#ifdef ATM_WITH_MYSQL
#include "atm/mysql_database.h"
#endif

#include <iostream>
#include <memory>
#include <string>

namespace {

void printUsage(const char* prog) {
    std::cout << "Usage: " << prog << " [--demo | --mysql] [--config <file>] [--hash-pin <pin>]\n\n"
              << "  --demo             Use the built-in in-memory bank (no MySQL needed)\n"
              << "  --mysql            Use MySQL (default when built with MySQL support)\n"
              << "  --config <file>    MySQL settings file (default: config.ini)\n"
              << "  --hash-pin <pin>   Print a salted hash for a PIN (for seeding accounts)\n"
              << "  --help             Show this help\n\n"
              << "MySQL settings can also come from ATM_DB_HOST, ATM_DB_PORT, ATM_DB_USER,\n"
              << "ATM_DB_PASSWORD and ATM_DB_NAME (these override the config file).\n";
}

}  // namespace

int main(int argc, char** argv) {
#ifdef ATM_WITH_MYSQL
    bool demo = false;
#else
    bool demo = true;
#endif
    std::string configPath = "config.ini";

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--demo") demo = true;
        else if (arg == "--mysql") demo = false;
        else if (arg == "--config" && i + 1 < argc) configPath = argv[++i];
        else if (arg == "--hash-pin" && i + 1 < argc) {
            const std::string pin = argv[++i];
            if (!atm::security::PinHasher::isValidPinFormat(pin)) {
                std::cerr << "A PIN must be exactly 4 digits.\n";
                return 1;
            }
            std::cout << atm::security::PinHasher::hash(pin) << '\n';
            return 0;
        } else if (arg == "--help" || arg == "-h") {
            printUsage(argv[0]);
            return 0;
        } else {
            std::cerr << "Unknown argument: " << arg << "\n\n";
            printUsage(argv[0]);
            return 1;
        }
    }

    std::unique_ptr<atm::Database> db;
    try {
        if (demo) {
            auto memory = std::make_unique<atm::InMemoryDatabase>();
            atm::InMemoryDatabase::seedDemoAccounts(*memory);
            db = std::move(memory);
            std::cout << "[demo mode] Using the in-memory bank. Demo cards:\n"
                      << "  4111 1111 1111 1111  PIN 1234  (Asha Verma)\n"
                      << "  4222 2222 2222 2222  PIN 4321  (Rohan Mehta)\n"
                      << "  4333 3333 3333 3333  PIN 2468  (Priya Nair)\n";
        } else {
#ifdef ATM_WITH_MYSQL
            atm::DbConfig config;
            config.loadFromFile(configPath);
            config.loadFromEnvironment();
            if (!config.isComplete()) {
                std::cerr << "MySQL settings are incomplete. Copy config.example to config.ini\n"
                             "or set ATM_DB_USER / ATM_DB_PASSWORD, or run with --demo.\n";
                return 1;
            }
            db = std::make_unique<atm::MySqlDatabase>(config);
            std::cout << "[mysql] Connected to " << config.database << " on " << config.host
                      << ":" << config.port << '\n';
#else
            std::cerr << "This build has no MySQL support (libmysqlclient was not found at\n"
                         "build time). Install it and rebuild, or run with --demo.\n";
            return 1;
#endif
        }

        atm::ATM machine(*db);
        atm::ConsoleUI ui(machine, std::cin, std::cout);
        ui.run();
    } catch (const atm::DatabaseError& e) {
        std::cerr << "Database error: " << e.what() << '\n';
        return 2;
    }
    return 0;
}
