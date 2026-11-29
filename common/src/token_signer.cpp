#include "tecflix/common/token_signer.hpp"

#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>

#include <charconv>
#include <ctime>

namespace tecflix::common {

namespace {

std::string toHex(const unsigned char* data, std::size_t length) {
    static constexpr char kDigits[] = "0123456789abcdef";
    std::string out;
    out.reserve(length * 2);
    for (std::size_t i = 0; i < length; ++i) {
        out.push_back(kDigits[data[i] >> 4]);
        out.push_back(kDigits[data[i] & 0x0F]);
    }
    return out;
}

template <typename T>
std::optional<T> parseNumber(const std::string& text) {
    T value{};
    auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (ec != std::errc{} || ptr != text.data() + text.size()) return std::nullopt;
    return value;
}

}  // namespace

TokenSigner::TokenSigner(std::string secret, std::chrono::seconds ttl)
    : secret_(std::move(secret)), ttl_(ttl) {}

std::string TokenSigner::sign(const std::string& payload) const {
    unsigned char mac[EVP_MAX_MD_SIZE];
    unsigned int macLength = 0;
    HMAC(EVP_sha256(), secret_.data(), static_cast<int>(secret_.size()),
         reinterpret_cast<const unsigned char*>(payload.data()), payload.size(), mac, &macLength);
    return toHex(mac, macLength);
}

std::string TokenSigner::issue(std::uint64_t userId) const {
    const auto expires = static_cast<std::int64_t>(std::time(nullptr)) + ttl_.count();
    const std::string payload = std::to_string(userId) + "." + std::to_string(expires);
    return payload + "." + sign(payload);
}

std::optional<std::uint64_t> TokenSigner::verify(const std::string& token) const {
    const auto firstDot = token.find('.');
    const auto secondDot = token.find('.', firstDot == std::string::npos ? 0 : firstDot + 1);
    if (firstDot == std::string::npos || secondDot == std::string::npos) return std::nullopt;

    const std::string payload = token.substr(0, secondDot);
    const std::string signature = token.substr(secondDot + 1);
    const std::string expected = sign(payload);
    if (signature.size() != expected.size() ||
        CRYPTO_memcmp(signature.data(), expected.data(), expected.size()) != 0) {
        return std::nullopt;
    }

    const auto userId = parseNumber<std::uint64_t>(token.substr(0, firstDot));
    const auto expires = parseNumber<std::int64_t>(token.substr(firstDot + 1, secondDot - firstDot - 1));
    if (!userId || !expires) return std::nullopt;
    if (*expires < static_cast<std::int64_t>(std::time(nullptr))) return std::nullopt;
    return userId;
}

std::optional<std::string> TokenSigner::bearer(const std::string& header) {
    static const std::string kPrefix = "Bearer ";
    if (header.size() <= kPrefix.size() || header.compare(0, kPrefix.size(), kPrefix) != 0) {
        return std::nullopt;
    }
    return header.substr(kPrefix.size());
}

}  // namespace tecflix::common
