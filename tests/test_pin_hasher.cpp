#include <doctest/doctest.h>

#include "atm/pin_hasher.h"

#include <string>
#include <vector>

using namespace atm::security;

namespace {
std::vector<std::uint8_t> bytes(const std::string& s) { return {s.begin(), s.end()}; }
}  // namespace

TEST_CASE("SHA-256 matches FIPS 180-4 test vectors") {
    CHECK(toHex(sha256(bytes(""))) ==
          "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(toHex(sha256(bytes("abc"))) ==
          "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(toHex(sha256(bytes("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"))) ==
          "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
}

TEST_CASE("PBKDF2-HMAC-SHA256 matches RFC 7914 / known test vectors") {
    CHECK(toHex(pbkdf2Sha256("password", bytes("salt"), 1, 32)) ==
          "120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b");
    CHECK(toHex(pbkdf2Sha256("password", bytes("salt"), 2, 32)) ==
          "ae4d0c95af6b46d32d0adff928f06dd02a303f8ef3c251dfd6e2d85a95474c43");
    CHECK(toHex(pbkdf2Sha256("password", bytes("salt"), 4096, 32)) ==
          "c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a");
}

TEST_CASE("hex round trip") {
    const std::vector<std::uint8_t> data = {0x00, 0x7f, 0xab, 0xff};
    CHECK(toHex(data) == "007fabff");
    CHECK(fromHex("007FABFF") == data);
    CHECK_THROWS(fromHex("abc"));
    CHECK_THROWS(fromHex("zz"));
}

TEST_CASE("PIN format validation") {
    CHECK(PinHasher::isValidPinFormat("1234"));
    CHECK(PinHasher::isValidPinFormat("0000"));
    CHECK_FALSE(PinHasher::isValidPinFormat("123"));
    CHECK_FALSE(PinHasher::isValidPinFormat("12345"));
    CHECK_FALSE(PinHasher::isValidPinFormat("12a4"));
    CHECK_FALSE(PinHasher::isValidPinFormat(""));
}

TEST_CASE("PIN hashes are salted and verifiable") {
    const std::string h1 = PinHasher::hash("1234", 1000);
    const std::string h2 = PinHasher::hash("1234", 1000);

    CHECK(h1.rfind("pbkdf2_sha256$1000$", 0) == 0);
    CHECK(h1.find("1234") == std::string::npos);  // plain PIN never appears
    CHECK(h1 != h2);                              // random salt per hash
    CHECK(PinHasher::verify("1234", h1));
    CHECK(PinHasher::verify("1234", h2));
    CHECK_FALSE(PinHasher::verify("4321", h1));
}

TEST_CASE("hashWithSalt is deterministic") {
    const std::vector<std::uint8_t> salt(16, 0x11);
    CHECK(PinHasher::hashWithSalt("1234", salt, 500) == PinHasher::hashWithSalt("1234", salt, 500));
}

TEST_CASE("verify rejects malformed hashes") {
    CHECK_FALSE(PinHasher::verify("1234", ""));
    CHECK_FALSE(PinHasher::verify("1234", "1234"));
    CHECK_FALSE(PinHasher::verify("1234", "md5$1$aa$bb"));
    CHECK_FALSE(PinHasher::verify("1234", "pbkdf2_sha256$0$aa$bb"));
    CHECK_FALSE(PinHasher::verify("1234", "pbkdf2_sha256$x$aa$bb"));
    CHECK_FALSE(PinHasher::verify("1234", "pbkdf2_sha256$10$zz$bb"));
    CHECK_FALSE(PinHasher::verify("1234", "pbkdf2_sha256$10$aa$"));
}
