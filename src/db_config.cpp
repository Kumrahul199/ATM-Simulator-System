#include "atm/db_config.h"

#include <cstdlib>
#include <fstream>
#include <stdexcept>

namespace atm {
namespace {

std::string trim(const std::string& s) {
    const auto begin = s.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos) return {};
    const auto end = s.find_last_not_of(" \t\r\n");
    return s.substr(begin, end - begin + 1);
}

unsigned int parsePort(const std::string& value) {
    try {
        const unsigned long port = std::stoul(value);
        if (port == 0 || port > 65535) throw std::out_of_range("port");
        return static_cast<unsigned int>(port);
    } catch (const std::exception&) {
        throw std::invalid_argument("invalid database port: " + value);
    }
}

}  // namespace

bool DbConfig::loadFromFile(const std::string& path) {
    std::ifstream file(path);
    if (!file) return false;
    std::string line;
    while (std::getline(file, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = trim(line.substr(0, eq));
        const std::string value = trim(line.substr(eq + 1));
        if (key == "db.host") host = value;
        else if (key == "db.port") port = parsePort(value);
        else if (key == "db.user") user = value;
        else if (key == "db.password") password = value;
        else if (key == "db.name") database = value;
    }
    return true;
}

void DbConfig::loadFromEnvironment() {
    if (const char* v = std::getenv("ATM_DB_HOST")) host = v;
    if (const char* v = std::getenv("ATM_DB_PORT")) port = parsePort(v);
    if (const char* v = std::getenv("ATM_DB_USER")) user = v;
    if (const char* v = std::getenv("ATM_DB_PASSWORD")) password = v;
    if (const char* v = std::getenv("ATM_DB_NAME")) database = v;
}

}  // namespace atm
