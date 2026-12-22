#include "atm/pin_hasher.h"

#include <array>
#include <cctype>
#include <random>
#include <sstream>
#include <stdexcept>

namespace atm::security {
namespace {

constexpr std::array<std::uint32_t, 64> kRoundConstants = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

constexpr std::uint32_t rotr(std::uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

void compress(std::array<std::uint32_t, 8>& state, const std::uint8_t* block) {
    std::array<std::uint32_t, 64> w{};
    for (int i = 0; i < 16; ++i) {
        w[i] = (std::uint32_t(block[i * 4]) << 24) | (std::uint32_t(block[i * 4 + 1]) << 16) |
               (std::uint32_t(block[i * 4 + 2]) << 8) | std::uint32_t(block[i * 4 + 3]);
    }
    for (int i = 16; i < 64; ++i) {
        const std::uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
        const std::uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    auto [a, b, c, d, e, f, g, h] = state;
    for (int i = 0; i < 64; ++i) {
        const std::uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
        const std::uint32_t ch = (e & f) ^ (~e & g);
        const std::uint32_t t1 = h + s1 + ch + kRoundConstants[i] + w[i];
        const std::uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
        const std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        const std::uint32_t t2 = s0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    state[0] += a; state[1] += b; state[2] += c; state[3] += d;
    state[4] += e; state[5] += f; state[6] += g; state[7] += h;
}

std::vector<std::uint8_t> hmacSha256(const std::vector<std::uint8_t>& key,
                                     const std::vector<std::uint8_t>& message) {
    constexpr std::size_t kBlock = 64;
    std::vector<std::uint8_t> k = key.size() > kBlock ? sha256(key) : key;
    k.resize(kBlock, 0);

    std::vector<std::uint8_t> inner(kBlock), outer(kBlock);
    for (std::size_t i = 0; i < kBlock; ++i) {
        inner[i] = k[i] ^ 0x36;
        outer[i] = k[i] ^ 0x5c;
    }
    inner.insert(inner.end(), message.begin(), message.end());
    const auto innerHash = sha256(inner);
    outer.insert(outer.end(), innerHash.begin(), innerHash.end());
    return sha256(outer);
}

std::vector<std::uint8_t> randomSalt(std::size_t length) {
    std::random_device rd;  // OS entropy source on macOS / Linux
    std::uniform_int_distribution<int> dist(0, 255);
    std::vector<std::uint8_t> salt(length);
    for (auto& b : salt) b = static_cast<std::uint8_t>(dist(rd));
    return salt;
}

}  // namespace

std::vector<std::uint8_t> sha256(const std::vector<std::uint8_t>& data) {
    std::array<std::uint32_t, 8> state = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                          0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::vector<std::uint8_t> msg = data;
    const std::uint64_t bitLength = static_cast<std::uint64_t>(data.size()) * 8;
    msg.push_back(0x80);
    while (msg.size() % 64 != 56) msg.push_back(0);
    for (int i = 7; i >= 0; --i) msg.push_back(static_cast<std::uint8_t>(bitLength >> (i * 8)));

    for (std::size_t off = 0; off < msg.size(); off += 64) compress(state, msg.data() + off);

    std::vector<std::uint8_t> digest(32);
    for (int i = 0; i < 8; ++i) {
        digest[i * 4] = static_cast<std::uint8_t>(state[i] >> 24);
        digest[i * 4 + 1] = static_cast<std::uint8_t>(state[i] >> 16);
        digest[i * 4 + 2] = static_cast<std::uint8_t>(state[i] >> 8);
        digest[i * 4 + 3] = static_cast<std::uint8_t>(state[i]);
    }
    return digest;
}

std::vector<std::uint8_t> pbkdf2Sha256(const std::string& password,
                                       const std::vector<std::uint8_t>& salt,
                                       std::uint32_t iterations, std::size_t keyLength) {
    if (iterations == 0) throw std::invalid_argument("iterations must be > 0");
    const std::vector<std::uint8_t> key(password.begin(), password.end());
    std::vector<std::uint8_t> output;
    for (std::uint32_t blockIndex = 1; output.size() < keyLength; ++blockIndex) {
        std::vector<std::uint8_t> msg = salt;
        msg.push_back(static_cast<std::uint8_t>(blockIndex >> 24));
        msg.push_back(static_cast<std::uint8_t>(blockIndex >> 16));
        msg.push_back(static_cast<std::uint8_t>(blockIndex >> 8));
        msg.push_back(static_cast<std::uint8_t>(blockIndex));
        auto u = hmacSha256(key, msg);
        auto t = u;
        for (std::uint32_t i = 1; i < iterations; ++i) {
            u = hmacSha256(key, u);
            for (std::size_t j = 0; j < t.size(); ++j) t[j] ^= u[j];
        }
        output.insert(output.end(), t.begin(), t.end());
    }
    output.resize(keyLength);
    return output;
}

std::string toHex(const std::vector<std::uint8_t>& bytes) {
    static const char* digits = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (auto b : bytes) {
        out.push_back(digits[b >> 4]);
        out.push_back(digits[b & 0x0f]);
    }
    return out;
}

std::vector<std::uint8_t> fromHex(const std::string& hex) {
    if (hex.size() % 2 != 0) throw std::invalid_argument("odd-length hex string");
    auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        throw std::invalid_argument("invalid hex digit");
    };
    std::vector<std::uint8_t> out(hex.size() / 2);
    for (std::size_t i = 0; i < out.size(); ++i)
        out[i] = static_cast<std::uint8_t>((nibble(hex[2 * i]) << 4) | nibble(hex[2 * i + 1]));
    return out;
}

bool PinHasher::isValidPinFormat(const std::string& pin) {
    if (pin.size() != 4) return false;
    for (char c : pin)
        if (!std::isdigit(static_cast<unsigned char>(c))) return false;
    return true;
}

std::string PinHasher::hash(const std::string& pin, std::uint32_t iterations) {
    return hashWithSalt(pin, randomSalt(16), iterations);
}

std::string PinHasher::hashWithSalt(const std::string& pin, const std::vector<std::uint8_t>& salt,
                                    std::uint32_t iterations) {
    const auto derived = pbkdf2Sha256(pin, salt, iterations, 32);
    return "pbkdf2_sha256$" + std::to_string(iterations) + "$" + toHex(salt) + "$" + toHex(derived);
}

bool PinHasher::verify(const std::string& pin, const std::string& encoded) {
    std::vector<std::string> parts;
    std::stringstream ss(encoded);
    std::string part;
    while (std::getline(ss, part, '$')) parts.push_back(part);
    if (parts.size() != 4 || parts[0] != "pbkdf2_sha256") return false;

    try {
        const unsigned long iterations = std::stoul(parts[1]);
        if (iterations == 0 || iterations > 10'000'000) return false;
        const auto salt = fromHex(parts[2]);
        const auto expected = fromHex(parts[3]);
        const auto actual =
            pbkdf2Sha256(pin, salt, static_cast<std::uint32_t>(iterations), expected.size());
        // Constant-time comparison: don't leak how many bytes matched.
        std::uint8_t diff = 0;
        for (std::size_t i = 0; i < expected.size(); ++i) diff |= actual[i] ^ expected[i];
        return diff == 0 && !expected.empty();
    } catch (const std::exception&) {
        return false;
    }
}

}  // namespace atm::security
