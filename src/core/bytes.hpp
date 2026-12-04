// Tipos y utilidades de bytes compartidos por todo el núcleo.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace cronk {

using Bytes = std::vector<std::uint8_t>;
using Block = std::array<std::uint8_t, 16>;  // bloque de 128 bits del motor de rondas

constexpr std::size_t kBlockSize = 16;

// Error de formato, de clave o de integridad. Su mensaje está pensado para el usuario.
class CryptoError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

inline Block xor_blocks(const Block& a, const Block& b) {
    Block r{};
    for (std::size_t i = 0; i < kBlockSize; ++i) r[i] = a[i] ^ b[i];
    return r;
}

inline void xor_into(Block& dst, const Block& src) {
    for (std::size_t i = 0; i < kBlockSize; ++i) dst[i] ^= src[i];
}

std::string to_hex(const std::uint8_t* data, std::size_t n);
inline std::string to_hex(const Bytes& b) { return to_hex(b.data(), b.size()); }
inline std::string to_hex(const Block& b) { return to_hex(b.data(), b.size()); }
Bytes from_hex(std::string_view hex);

// Bits de un bloque como texto "0101 1100 ...", para el modo Proceso.
std::string to_bits(const Block& b, std::size_t max_bytes = 16);

void put_u16(Bytes& out, std::uint16_t v);
void put_u64(Bytes& out, std::uint64_t v);
std::uint16_t get_u16(const std::uint8_t* p);
std::uint64_t get_u64(const std::uint8_t* p);

// Comparación en tiempo constante: no se detiene en el primer byte distinto, para no revelar
// por el tiempo de respuesta cuántos bytes de la etiqueta acertó un atacante.
bool constant_time_equal(const std::uint8_t* a, const std::uint8_t* b, std::size_t n);

}  // namespace cronk
