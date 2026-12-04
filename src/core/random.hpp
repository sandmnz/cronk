// Números aleatorios del sistema operativo (única pieza que no es propia de Cronk).
#pragma once

#include <gmpxx.h>

#include "core/bytes.hpp"

namespace cronk {

// Linux: getrandom(); Windows: BCryptGenRandom; macOS: arc4random_buf.
void random_fill(std::uint8_t* out, std::size_t n);
Bytes random_bytes(std::size_t n);
Block random_block();

// Entero uniforme en [low, high]. Se descartan los valores fuera de rango en lugar de usar
// módulo, porque el módulo favorecería a los números pequeños.
mpz_class random_range(const mpz_class& low, const mpz_class& high);

// Generador determinista y PÚBLICO (SplitMix64) para fijar constantes del diseño: la matriz H,
// las constantes de ronda y la búsqueda de la S-box. No es criptográfico ni necesita serlo:
// cualquiera debe poder regenerar esas constantes y comprobar que no esconden nada.
class SplitMix64 {
public:
    explicit SplitMix64(std::uint64_t seed) : state_(seed) {}
    std::uint64_t next() {
        std::uint64_t z = (state_ += 0x9E3779B97F4A7C15ULL);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    }

private:
    std::uint64_t state_;
};

}  // namespace cronk
