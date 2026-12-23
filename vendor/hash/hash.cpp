#include "hash.h"
#include <fstream>
#include <stdexcept>

extern "C" {
#include "sha256/sha256.h"
}

static std::string to_hex(const unsigned char * digest, size_t len) {
    static const char hex[] = "0123456789abcdef";

    std::string out;
    out.reserve(2*len);
    for (size_t i = 0; i < len; ++i) {
        out += hex[digest[i] >> 4];
        out += hex[digest[i] & 0xf];
    }
    return out;
}

std::array<uint8_t, 32> hash_sha256(const void * data, size_t len) {
    std::array<uint8_t, SHA256_DIGEST_SIZE> digest;
    sha256_hash(digest.data(), (const unsigned char *) data, len);
    return digest;
}

std::string hash_sha256_hex(const void * data, size_t len) {
    const auto digest = hash_sha256(data, len);
    return to_hex(digest.data(), digest.size());
}

std::string hash_sha256_file(const std::string & path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("cannot open file for SHA-256: " + path);
    sha256_t state;
    sha256_init(&state);
    std::array<unsigned char, 65536> bytes;
    while (input) {
        input.read(reinterpret_cast<char *>(bytes.data()), bytes.size());
        sha256_update(&state, bytes.data(), size_t(input.gcount()));
    }
    if (!input.eof()) throw std::runtime_error("incomplete SHA-256 file read: " + path);
    std::array<unsigned char, SHA256_DIGEST_SIZE> digest;
    sha256_final(&state, digest.data());
    return to_hex(digest.data(), digest.size());
}
