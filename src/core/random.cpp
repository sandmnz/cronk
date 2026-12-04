#include "core/random.hpp"

#if defined(_WIN32)
#include <windows.h>
#include <bcrypt.h>
#elif defined(__APPLE__)
#include <stdlib.h>
#else
#include <sys/random.h>
#include <cerrno>
#endif

namespace cronk {

void random_fill(std::uint8_t* out, std::size_t n) {
#if defined(_WIN32)
    if (BCryptGenRandom(nullptr, out, static_cast<ULONG>(n), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
        throw CryptoError("El sistema no entregó números aleatorios.");
#elif defined(__APPLE__)
    arc4random_buf(out, n);
#else
    std::size_t done = 0;
    while (done < n) {
        ssize_t r = getrandom(out + done, n - done, 0);
        if (r < 0) {
            if (errno == EINTR) continue;
            throw CryptoError("El sistema no entregó números aleatorios.");
        }
        done += static_cast<std::size_t>(r);
    }
#endif
}

Bytes random_bytes(std::size_t n) {
    Bytes b(n);
    random_fill(b.data(), n);
    return b;
}

Block random_block() {
    Block b{};
    random_fill(b.data(), b.size());
    return b;
}

mpz_class random_range(const mpz_class& low, const mpz_class& high) {
    if (high < low) throw std::invalid_argument("random_range: intervalo vacío");
    mpz_class span = high - low + 1;
    std::size_t bits = mpz_sizeinbase(span.get_mpz_t(), 2);
    std::size_t nbytes = (bits + 7) / 8;
    for (;;) {
        Bytes buf = random_bytes(nbytes);
        // Se recortan los bits sobrantes del byte alto para que el rechazo sea poco frecuente.
        unsigned extra = static_cast<unsigned>(nbytes * 8 - bits);
        buf[0] &= static_cast<std::uint8_t>(0xFF >> extra);
        mpz_class v;
        mpz_import(v.get_mpz_t(), buf.size(), 1, 1, 1, 0, buf.data());
        if (v < span) return low + v;
    }
}

}  // namespace cronk
