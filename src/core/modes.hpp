// Construcciones sobre el motor de rondas: resumen propio, modo CBC y CBC-MAC.
#pragma once

#include "core/round_engine.hpp"

namespace cronk {

// Resumen propio (Davies-Meyer): h_j = E_{t_j}(h_{j−1}) ⊕ h_{j−1}, con t_j cada trozo de 128 bits
// del mensaje usado como clave. La suma final con h_{j−1} es lo que impide deshacerlo descifrando.
// El relleno añade 0x80, ceros y la longitud en bits (fortalecimiento de Merkle-Damgård), para que
// dos mensajes de distinto largo no puedan terminar en el mismo último bloque.
class OwnHash {
public:
    explicit OwnHash(const RoundEngine& engine = RoundEngine::cronk());
    OwnHash& update(const std::uint8_t* data, std::size_t n);
    OwnHash& update(const Bytes& b) { return update(b.data(), b.size()); }
    OwnHash& update(std::string_view s) {
        return update(reinterpret_cast<const std::uint8_t*>(s.data()), s.size());
    }
    Block finish();

    static Block digest(const Bytes& data);

private:
    void compress(const Block& t);

    const RoundEngine& engine_;
    Block h_;
    Block buffer_{};
    std::size_t buffered_ = 0;
    std::uint64_t total_ = 0;
};

// CBC: c_i = E(m_i ⊕ c_{i−1}), c_0 = IV. El último bloque se rellena al estilo PKCS#7.
class CbcEncryptor {
public:
    CbcEncryptor(const RoundEngine& engine, const Block& key, const Block& iv);
    Bytes update(const std::uint8_t* data, std::size_t n);
    Bytes finish();

private:
    const RoundEngine& engine_;
    KeySchedule ks_;
    Block prev_;
    Block buffer_{};
    std::size_t buffered_ = 0;
};

// Descifrado CBC. Retiene el último bloque hasta finish(), porque solo ahí se sabe que es el
// último y hay que quitarle el relleno.
class CbcDecryptor {
public:
    CbcDecryptor(const RoundEngine& engine, const Block& key, const Block& iv);
    Bytes update(const std::uint8_t* data, std::size_t n);
    Bytes finish();  // lanza CryptoError si el relleno no es válido

private:
    const RoundEngine& engine_;
    KeySchedule ks_;
    Block prev_;
    Block buffer_{};
    std::size_t buffered_ = 0;
    bool has_pending_ = false;
    Block pending_{};
};

// CBC-MAC con IV cero. Solo es seguro con mensajes de longitud fija o que empiezan con su
// longitud: el contenedor siempre empieza con ella, por eso begin() la exige.
class CbcMac {
public:
    CbcMac(const RoundEngine& engine, const Block& key);
    void begin(std::uint64_t total_length);
    void update(const std::uint8_t* data, std::size_t n);
    void update(const Bytes& b) { update(b.data(), b.size()); }
    Block finish();

private:
    void absorb(const Block& b);

    const RoundEngine& engine_;
    KeySchedule ks_;
    Block state_{};
    Block buffer_{};
    std::size_t buffered_ = 0;
    std::uint64_t expected_ = 0, seen_ = 0;
};

}  // namespace cronk
