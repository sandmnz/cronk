#include "core/modes.hpp"

#include <cstring>

namespace cronk {

namespace {
// Valor inicial del resumen: el texto "Cronk/resumen/v1" (16 bytes exactos), sin nada oculto.
constexpr char kHashIv[] = "Cronk/resumen/v1";
}  // namespace

// ------------------------------------------------------------------------------ resumen

OwnHash::OwnHash(const RoundEngine& engine) : engine_(engine) {
    std::memcpy(h_.data(), kHashIv, kBlockSize);
}

void OwnHash::compress(const Block& t) {
    KeySchedule ks = engine_.expand_key(t);
    Block e = engine_.encrypt(h_, ks);
    xor_into(e, h_);
    h_ = e;
}

OwnHash& OwnHash::update(const std::uint8_t* data, std::size_t n) {
    total_ += n;
    for (std::size_t i = 0; i < n; ++i) {
        buffer_[buffered_++] = data[i];
        if (buffered_ == kBlockSize) {
            compress(buffer_);
            buffered_ = 0;
        }
    }
    return *this;
}

Block OwnHash::finish() {
    std::uint64_t bits = total_ * 8;
    std::uint8_t one = 0x80, zero = 0;
    std::uint64_t saved = total_;
    update(&one, 1);
    while (buffered_ != kBlockSize - 8) update(&zero, 1);
    Bytes len;
    put_u64(len, bits);
    update(len.data(), len.size());
    total_ = saved;
    return h_;
}

Block OwnHash::digest(const Bytes& data) {
    return OwnHash().update(data).finish();
}

// ------------------------------------------------------------------------------ CBC

CbcEncryptor::CbcEncryptor(const RoundEngine& engine, const Block& key, const Block& iv)
    : engine_(engine), ks_(engine.expand_key(key)), prev_(iv) {}

Bytes CbcEncryptor::update(const std::uint8_t* data, std::size_t n) {
    Bytes out;
    out.reserve(n + kBlockSize);
    for (std::size_t i = 0; i < n; ++i) {
        buffer_[buffered_++] = data[i];
        if (buffered_ == kBlockSize) {
            prev_ = engine_.encrypt(xor_blocks(buffer_, prev_), ks_);
            out.insert(out.end(), prev_.begin(), prev_.end());
            buffered_ = 0;
        }
    }
    return out;
}

Bytes CbcEncryptor::finish() {
    // PKCS#7: siempre se añade relleno (de 1 a 16 bytes), así al descifrar no hay ambigüedad.
    auto pad = static_cast<std::uint8_t>(kBlockSize - buffered_);
    Bytes padding(pad, pad);
    return update(padding.data(), padding.size());
}

CbcDecryptor::CbcDecryptor(const RoundEngine& engine, const Block& key, const Block& iv)
    : engine_(engine), ks_(engine.expand_key(key)), prev_(iv) {}

Bytes CbcDecryptor::update(const std::uint8_t* data, std::size_t n) {
    Bytes out;
    out.reserve(n + kBlockSize);
    for (std::size_t i = 0; i < n; ++i) {
        buffer_[buffered_++] = data[i];
        if (buffered_ == kBlockSize) {
            if (has_pending_) out.insert(out.end(), pending_.begin(), pending_.end());
            pending_ = xor_blocks(engine_.decrypt(buffer_, ks_), prev_);
            has_pending_ = true;
            prev_ = buffer_;
            buffered_ = 0;
        }
    }
    return out;
}

Bytes CbcDecryptor::finish() {
    if (buffered_ != 0 || !has_pending_) throw CryptoError("El cifrado no tiene bloques completos.");
    std::uint8_t pad = pending_[kBlockSize - 1];
    if (pad == 0 || pad > kBlockSize) throw CryptoError("Relleno inválido.");
    for (std::size_t i = kBlockSize - pad; i < kBlockSize; ++i)
        if (pending_[i] != pad) throw CryptoError("Relleno inválido.");
    return Bytes(pending_.begin(), pending_.end() - pad);
}

// ------------------------------------------------------------------------------ CBC-MAC

CbcMac::CbcMac(const RoundEngine& engine, const Block& key)
    : engine_(engine), ks_(engine.expand_key(key)) {}

void CbcMac::absorb(const Block& b) {
    state_ = engine_.encrypt(xor_blocks(state_, b), ks_);
}

void CbcMac::begin(std::uint64_t total_length) {
    expected_ = total_length;
    Bytes len;
    put_u64(len, total_length);
    seen_ = 0;
    for (std::uint8_t c : len) {
        buffer_[buffered_++] = c;
    }
}

void CbcMac::update(const std::uint8_t* data, std::size_t n) {
    seen_ += n;
    for (std::size_t i = 0; i < n; ++i) {
        buffer_[buffered_++] = data[i];
        if (buffered_ == kBlockSize) {
            absorb(buffer_);
            buffered_ = 0;
        }
    }
}

Block CbcMac::finish() {
    if (seen_ != expected_) throw CryptoError("La longitud autenticada no coincide.");
    if (buffered_ > 0) {
        for (std::size_t i = buffered_; i < kBlockSize; ++i) buffer_[i] = 0;
        absorb(buffer_);
        buffered_ = 0;
    }
    return state_;
}

}  // namespace cronk
