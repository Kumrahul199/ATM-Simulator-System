#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace atm::security {

/// Raw SHA-256 digest of `data` (FIPS 180-4).
std::vector<std::uint8_t> sha256(const std::vector<std::uint8_t>& data);

/// PBKDF2-HMAC-SHA256 key derivation (RFC 8018).
std::vector<std::uint8_t> pbkdf2Sha256(const std::string& password,
                                       const std::vector<std::uint8_t>& salt,
                                       std::uint32_t iterations,
                                       std::size_t keyLength);

std::string toHex(const std::vector<std::uint8_t>& bytes);
std::vector<std::uint8_t> fromHex(const std::string& hex);

/// Hashes PINs with a random per-PIN salt. Only the encoded hash is ever
/// stored; the plain PIN never leaves memory.
///
/// Encoded format: `pbkdf2_sha256$<iterations>$<salt-hex>$<hash-hex>`
class PinHasher {
public:
    static constexpr std::uint32_t kDefaultIterations = 50'000;

    /// A PIN is exactly 4 decimal digits.
    static bool isValidPinFormat(const std::string& pin);

    static std::string hash(const std::string& pin,
                            std::uint32_t iterations = kDefaultIterations);

    /// Deterministic variant used by tests and seed generation.
    static std::string hashWithSalt(const std::string& pin,
                                    const std::vector<std::uint8_t>& salt,
                                    std::uint32_t iterations = kDefaultIterations);

    /// Constant-time comparison against a stored encoded hash.
    static bool verify(const std::string& pin, const std::string& encoded);
};

}  // namespace atm::security
