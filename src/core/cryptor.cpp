#include "core/cryptor.hpp"

#include <cstring>
#include <fstream>
#include <sstream>

#include "core/base64.hpp"
#include "core/random.hpp"

namespace cronk {

namespace {

constexpr char kMagic[4] = {'C', 'R', 'N', 'K'};
constexpr std::uint8_t kVersion = 1;
constexpr std::size_t kFixedHeader = 4 + 1 + 1 + 2 + 8;  // magia, versión, rondas, tamaño, huella
constexpr std::size_t kTagSize = 16;
constexpr std::size_t kChunk = 64 * 1024;
constexpr std::size_t kMaxName = 1024;

struct SessionKeys {
    Block master, encryption, mac;
};

// K = R("Cronk/1/kdf" ‖ S ‖ A ‖ clave pública); K_cif = E_K(1) y K_mac = E_K(2).
// Mezclar A y la clave pública ata el secreto a este mensaje y a este destinatario.
SessionKeys derive_keys(const RoundEngine& engine, const MatrixGroup& grp, const Mat2& shared,
                        const Bytes& a_encoded, const PublicKey& to) {
    SessionKeys k;
    k.master = OwnHash(engine)
                   .update("Cronk/1/kdf")
                   .update(grp.encode(shared))
                   .update(a_encoded)
                   .update(to.canonical_bytes())
                   .finish();
    KeySchedule ks = engine.expand_key(k.master);
    Block one{}, two{};
    one[15] = 1;
    two[15] = 2;
    k.encryption = engine.encrypt(one, ks);
    k.mac = engine.encrypt(two, ks);
    return k;
}

std::string shorten(const std::string& hex, std::size_t keep = 24) {
    if (hex.size() <= 2 * keep) return hex;
    return hex.substr(0, keep) + "..." + hex.substr(hex.size() - 8) + "  (" +
           std::to_string(hex.size() * 4) + " bits)";
}

std::string mat_short(const Mat2& m) {
    return "[[" + shorten(m.a.get_str(16), 8) + ", " + shorten(m.b.get_str(16), 8) + "], [" +
           shorten(m.c.get_str(16), 8) + ", " + shorten(m.d.get_str(16), 8) + "]]";
}

void check_cancel(const CancelFn& cancel) {
    if (cancel && cancel()) throw CancelledError();
}

void read_exact(std::istream& in, std::uint8_t* dst, std::size_t n) {
    in.read(reinterpret_cast<char*>(dst), static_cast<std::streamsize>(n));
    if (static_cast<std::size_t>(in.gcount()) != n) throw CryptoError("El contenedor está truncado.");
}

void write_bytes(std::ostream& out, const Bytes& b) {
    out.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
    if (!out) throw CryptoError("No se pudo escribir el resultado.");
}

void trace_rounds(const RoundEngine& engine, const Block& key, const Block& first_input,
                  Trace& trace) {
    KeySchedule ks = engine.expand_key(key);
    std::vector<Block> states = engine.trace_encrypt(first_input, ks);
    TraceStep step{"Motor de rondas (primer bloque)",
                   "Primero se suma la subclave K0; luego cada ronda sustituye los 32 nibbles con "
                   "la S-box, multiplica por la matriz binaria H (estilo Hill) y suma su subclave.",
                   {}};
    step.values.emplace_back("Entrada", to_bits(states[0], 4) + " ...");
    step.values.emplace_back("XOR K0", to_bits(states[1], 4) + " ...");
    for (std::size_t r = 2; r < states.size(); ++r)
        step.values.emplace_back("Ronda " + std::to_string(r - 1), to_bits(states[r], 4) + " ...");
    step.values.emplace_back("Bloque cifrado", to_hex(states.back()));
    trace.push_back(step);
}

}  // namespace

// ------------------------------------------------------------------------------ cifrar

void Cryptor::encrypt_stream(const PublicKey& to, std::istream& in, std::uint64_t in_size,
                             std::ostream& out, const std::string& name, const ProgressFn& progress,
                             const CancelFn& cancel, Trace* trace) const {
    if (name.size() > kMaxName) throw CryptoError("Nombre de archivo demasiado largo.");
    MatrixGroup grp(to.params);
    mpz_class a = random_range(2, to.params.q - 1);  // secreto efímero: nuevo en cada mensaje
    Mat2 big_a = grp.g_pow(a);
    Mat2 shared = grp.pow(to.y, a);
    Bytes a_encoded = grp.encode(big_a);
    SessionKeys keys = derive_keys(engine_, grp, shared, a_encoded, to);
    Block iv = random_block();

    Bytes header(kMagic, kMagic + 4);
    header.push_back(kVersion);
    header.push_back(static_cast<std::uint8_t>(engine_.rounds()));
    put_u16(header, static_cast<std::uint16_t>(to.params.element_bytes()));
    Bytes fp = to.fingerprint();
    header.insert(header.end(), fp.begin(), fp.end());
    header.insert(header.end(), a_encoded.begin(), a_encoded.end());
    header.insert(header.end(), iv.begin(), iv.end());

    std::uint64_t payload_len = 2 + name.size() + in_size;
    std::uint64_t cipher_len = (payload_len / kBlockSize + 1) * kBlockSize;
    CbcMac mac(engine_, keys.mac);
    mac.begin(header.size() + cipher_len);
    mac.update(header);
    write_bytes(out, header);

    CbcEncryptor cbc(engine_, keys.encryption, iv);
    Bytes prefix;
    put_u16(prefix, static_cast<std::uint16_t>(name.size()));
    prefix.insert(prefix.end(), name.begin(), name.end());
    Bytes first_plain_block = prefix;  // para la traza
    Bytes produced = cbc.update(prefix.data(), prefix.size());
    mac.update(produced);
    write_bytes(out, produced);

    std::vector<char> buf(kChunk);
    std::uint64_t done = 0;
    while (done < in_size) {
        check_cancel(cancel);
        std::size_t want = static_cast<std::size_t>(std::min<std::uint64_t>(kChunk, in_size - done));
        in.read(buf.data(), static_cast<std::streamsize>(want));
        auto got = static_cast<std::size_t>(in.gcount());
        if (got != want) throw CryptoError("No se pudo leer toda la entrada.");
        if (trace && first_plain_block.size() < kBlockSize)
            first_plain_block.insert(first_plain_block.end(), buf.data(),
                                     buf.data() + std::min(got, kBlockSize));
        produced = cbc.update(reinterpret_cast<const std::uint8_t*>(buf.data()), got);
        mac.update(produced);
        write_bytes(out, produced);
        done += got;
        if (progress) progress(done, in_size);
    }
    produced = cbc.finish();
    mac.update(produced);
    write_bytes(out, produced);
    Block tag = mac.finish();
    write_bytes(out, Bytes(tag.begin(), tag.end()));
    if (progress) progress(in_size, in_size);

    if (trace) {
        trace->clear();
        trace->push_back({"1. Clave pública del destinatario",
                          "Cronk usa sus parámetros (p, q, G) y su matriz pública Y = G^x.",
                          {{"Nombre", to.label},
                           {"Perfil", to.params.profile},
                           {"p", std::to_string(to.params.p_bits()) + " bits"},
                           {"Huella", to.fingerprint_text()}}});
        trace->push_back({"2. Secreto efímero de este mensaje",
                          "Un número a nuevo en cada cifrado. Se envía A = G^a; a se olvida.",
                          {{"a", shorten(a.get_str(16))}, {"A = G^a", mat_short(big_a)}}});
        trace->push_back({"3. Secreto compartido",
                          "El emisor calcula S = Y^a. El receptor obtendrá lo mismo con A^x, "
                          "porque (G^x)^a = (G^a)^x.",
                          {{"S = Y^a", mat_short(shared)}}});
        trace->push_back({"4. Claves derivadas con el resumen propio",
                          "K = R(S || A || clave pública); la clave de cifrado y la de autenticación "
                          "salen de cifrar las constantes 1 y 2 con K.",
                          {{"K maestra", to_hex(keys.master)},
                           {"K_cif", to_hex(keys.encryption)},
                           {"K_mac", to_hex(keys.mac)},
                           {"IV (nonce)", to_hex(iv)}}});
        Block first{};
        std::size_t take = std::min(first_plain_block.size(), kBlockSize);
        std::memcpy(first.data(), first_plain_block.data(), take);
        if (take < kBlockSize)
            std::memset(first.data() + take, static_cast<int>(kBlockSize - (payload_len % kBlockSize)),
                        kBlockSize - take);
        Block chained = xor_blocks(first, iv);
        trace->push_back({"5. Encadenado CBC del primer bloque",
                          "Cada bloque de 128 bits se suma (XOR) con el bloque cifrado anterior; el "
                          "primero, con el IV. Así dos bloques iguales nunca se cifran igual.",
                          {{"Bloque en claro", to_bits(first, 4) + " ..."},
                           {"XOR IV", to_bits(chained, 4) + " ..."}}});
        trace_rounds(engine_, keys.encryption, chained, *trace);
        trace->back().title = "6. " + trace->back().title;
        trace->push_back({"7. Etiqueta CBC-MAC",
                          "Se cifra en cadena todo el contenedor con K_mac; el último bloque es la "
                          "etiqueta. Si cambia un solo bit, no coincidirá.",
                          {{"Etiqueta", to_hex(tag)},
                           {"Tamaño", std::to_string(in_size) + " bytes a " +
                                          std::to_string(header.size() + cipher_len + kTagSize) +
                                          " bytes"}}});
    }
}

// ------------------------------------------------------------------------------ descifrar

std::string Cryptor::decrypt_stream(const PrivateKey& key, std::istream& in, std::ostream& out,
                                    const ProgressFn& progress, const CancelFn& cancel,
                                    Trace* trace) const {
    const PublicKey& me = key.pub;
    MatrixGroup grp(me.params);
    in.seekg(0, std::ios::end);
    auto total = static_cast<std::uint64_t>(in.tellg());
    in.seekg(0, std::ios::beg);

    std::uint8_t fixed[kFixedHeader];
    if (total < kFixedHeader) throw CryptoError("No es un archivo cifrado con Cronk.");
    read_exact(in, fixed, kFixedHeader);
    if (std::memcmp(fixed, kMagic, 4) != 0) throw CryptoError("No es un archivo cifrado con Cronk.");
    if (fixed[4] != kVersion) throw CryptoError("Versión de contenedor no soportada.");
    if (fixed[5] != engine_.rounds())
        throw CryptoError("El contenedor usa otro número de rondas (" + std::to_string(fixed[5]) + ").");
    if (!constant_time_equal(fixed + 8, me.fingerprint().data(), 8))
        throw CryptoError("Este contenido no fue cifrado para tu clave (" + me.fingerprint_text() + ").");
    if (get_u16(fixed + 6) != me.params.element_bytes())
        throw CryptoError("El contenedor no coincide con el tamaño de tu clave.");

    std::size_t header_len = kFixedHeader + grp.encoded_size() + kBlockSize;
    if (total < header_len + kBlockSize + kTagSize ||
        (total - header_len - kTagSize) % kBlockSize != 0)
        throw CryptoError("El contenedor está truncado o dañado.");
    std::uint64_t cipher_len = total - header_len - kTagSize;

    Bytes header(fixed, fixed + kFixedHeader);
    header.resize(header_len);
    read_exact(in, header.data() + kFixedHeader, header_len - kFixedHeader);
    Bytes a_encoded(header.begin() + kFixedHeader, header.begin() + kFixedHeader + grp.encoded_size());
    Mat2 big_a = grp.decode(a_encoded.data());
    if (!grp.is_valid_element(big_a))
        throw CryptoError("La matriz A del contenedor no es válida: datos manipulados.");
    Block iv;
    std::memcpy(iv.data(), header.data() + header_len - kBlockSize, kBlockSize);

    Mat2 shared = grp.pow(big_a, key.x);
    SessionKeys keys = derive_keys(engine_, grp, shared, a_encoded, me);

    // Pasada 1: verificar la etiqueta sobre todo el contenedor.
    CbcMac mac(engine_, keys.mac);
    mac.begin(header_len + cipher_len);
    mac.update(header);
    std::vector<std::uint8_t> buf(kChunk);
    std::uint64_t left = cipher_len, steps_total = 2 * cipher_len, steps_done = 0;
    while (left > 0) {
        check_cancel(cancel);
        auto n = static_cast<std::size_t>(std::min<std::uint64_t>(kChunk, left));
        read_exact(in, buf.data(), n);
        mac.update(buf.data(), n);
        left -= n;
        steps_done += n;
        if (progress) progress(steps_done, steps_total);
    }
    std::uint8_t tag[kTagSize];
    read_exact(in, tag, kTagSize);
    Block expected = mac.finish();
    if (!constant_time_equal(expected.data(), tag, kTagSize))
        throw CryptoError("La etiqueta no coincide: el contenido fue modificado o está dañado.");

    // Pasada 2: descifrar.
    in.clear();
    in.seekg(static_cast<std::streamoff>(header_len), std::ios::beg);
    CbcDecryptor cbc(engine_, keys.encryption, iv);
    Bytes prefix;
    bool have_name = false;
    std::string name;
    auto emit = [&](const Bytes& plain) {
        if (have_name) {
            write_bytes(out, plain);
            return;
        }
        prefix.insert(prefix.end(), plain.begin(), plain.end());
        if (prefix.size() < 2) return;
        std::size_t name_len = get_u16(prefix.data());
        if (name_len > kMaxName) throw CryptoError("Nombre de archivo inválido en el contenedor.");
        if (prefix.size() < 2 + name_len) return;
        name.assign(prefix.begin() + 2, prefix.begin() + 2 + static_cast<std::ptrdiff_t>(name_len));
        have_name = true;
        write_bytes(out, Bytes(prefix.begin() + 2 + static_cast<std::ptrdiff_t>(name_len), prefix.end()));
    };
    left = cipher_len;
    while (left > 0) {
        check_cancel(cancel);
        auto n = static_cast<std::size_t>(std::min<std::uint64_t>(kChunk, left));
        read_exact(in, buf.data(), n);
        emit(cbc.update(buf.data(), n));
        left -= n;
        steps_done += n;
        if (progress) progress(steps_done, steps_total);
    }
    emit(cbc.finish());
    if (!have_name) throw CryptoError("Contenido descifrado incompleto.");

    // El nombre viene de quien cifró: se queda solo con la última parte para que no pueda
    // escribir fuera de la carpeta elegida ("../../algo").
    name = std::filesystem::path(name).filename().string();

    if (trace) {
        trace->clear();
        trace->push_back({"1. Huella", "El contenedor dice para qué clave se cifró; coincide con la tuya.",
                          {{"Huella", me.fingerprint_text()}, {"Perfil", me.params.profile}}});
        trace->push_back({"2. Secreto compartido",
                          "Con tu secreto x calculas S = A^x, la misma matriz que obtuvo el emisor.",
                          {{"A recibida", mat_short(big_a)}, {"S = A^x", mat_short(shared)}}});
        trace->push_back({"3. Claves derivadas",
                          "Las mismas operaciones que el emisor dan las mismas claves.",
                          {{"K_cif", to_hex(keys.encryption)}, {"K_mac", to_hex(keys.mac)},
                           {"IV", to_hex(iv)}}});
        trace->push_back({"4. Etiqueta verificada",
                          "Antes de descifrar se recalcula el CBC-MAC; si no coincidiera, se "
                          "rechazaría el contenido sin descifrar nada.",
                          {{"Etiqueta", to_hex(expected)}}});
        trace->push_back({"5. Descifrado CBC",
                          "Cada bloque deshace las rondas (XOR subclave, H inversa, S-box inversa) y se "
                          "suma con el bloque cifrado anterior. Al final se quita el relleno.",
                          {{"Bloques", std::to_string(cipher_len / kBlockSize)}}});
    }
    return name;
}

// ------------------------------------------------------------------------------ envoltorios

Bytes Cryptor::encrypt_bytes(const PublicKey& to, const Bytes& data, const std::string& name,
                             Trace* trace) const {
    std::istringstream in(std::string(data.begin(), data.end()));
    std::ostringstream out;
    encrypt_stream(to, in, data.size(), out, name, {}, {}, trace);
    std::string s = out.str();
    return Bytes(s.begin(), s.end());
}

DecryptedBytes Cryptor::decrypt_bytes(const PrivateKey& key, const Bytes& container,
                                      Trace* trace) const {
    std::istringstream in(std::string(container.begin(), container.end()));
    std::ostringstream out;
    DecryptedBytes r;
    r.name = decrypt_stream(key, in, out, {}, {}, trace);
    std::string s = out.str();
    r.data.assign(s.begin(), s.end());
    return r;
}

std::string Cryptor::encrypt_text(const PublicKey& to, const std::string& utf8, Trace* trace) const {
    return kTextPrefix + base64_encode(encrypt_bytes(to, Bytes(utf8.begin(), utf8.end()), "", trace));
}

bool Cryptor::looks_encrypted(const std::string& text) {
    std::size_t i = 0;
    while (i < text.size() && (text[i] == ' ' || text[i] == '\n' || text[i] == '\r' || text[i] == '\t'))
        ++i;
    return text.compare(i, std::strlen(kTextPrefix), kTextPrefix) == 0;
}

std::string Cryptor::decrypt_text(const PrivateKey& key, const std::string& armored,
                                  Trace* trace) const {
    std::size_t pos = armored.find(kTextPrefix);
    if (pos == std::string::npos) throw CryptoError("El texto no empieza con CRONK1:");
    Bytes data = base64_decode(std::string_view(armored).substr(pos + std::strlen(kTextPrefix)));
    Bytes plain = decrypt_bytes(key, data, trace).data;
    return std::string(plain.begin(), plain.end());
}

std::filesystem::path unique_path(const std::filesystem::path& wanted) {
    if (!std::filesystem::exists(wanted)) return wanted;
    std::string stem = wanted.stem().string(), ext = wanted.extension().string();
    for (int i = 1;; ++i) {
        auto candidate = wanted.parent_path() / (stem + " (" + std::to_string(i) + ")" + ext);
        if (!std::filesystem::exists(candidate)) return candidate;
    }
}

void Cryptor::encrypt_file(const PublicKey& to, const std::filesystem::path& src,
                           const std::filesystem::path& dst, const ProgressFn& progress,
                           const CancelFn& cancel) const {
    std::ifstream in(src, std::ios::binary);
    if (!in) throw CryptoError("No se pudo abrir " + src.filename().string());
    std::uint64_t size = std::filesystem::file_size(src);
    auto tmp = dst;
    tmp += ".part";
    try {
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            if (!out) throw CryptoError("No se pudo crear " + dst.filename().string());
            encrypt_stream(to, in, size, out, src.filename().string(), progress, cancel);
        }
        std::filesystem::rename(tmp, dst);
    } catch (...) {
        std::error_code ec;
        std::filesystem::remove(tmp, ec);
        throw;
    }
}

std::filesystem::path Cryptor::decrypt_file(const PrivateKey& key, const std::filesystem::path& src,
                                            const std::filesystem::path& dst_dir,
                                            const ProgressFn& progress,
                                            const CancelFn& cancel) const {
    std::ifstream in(src, std::ios::binary);
    if (!in) throw CryptoError("No se pudo abrir " + src.filename().string());
    auto tmp = unique_path(dst_dir / (src.filename().string() + ".part"));
    std::string name;
    try {
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            if (!out) throw CryptoError("No se pudo escribir en " + dst_dir.string());
            name = decrypt_stream(key, in, out, progress, cancel);
        }
        if (name.empty()) {
            name = src.stem().string();
            if (src.extension() != kFileExtension) name += ".descifrado";
        }
        auto dst = unique_path(dst_dir / name);
        std::filesystem::rename(tmp, dst);
        return dst;
    } catch (...) {
        std::error_code ec;
        std::filesystem::remove(tmp, ec);
        throw;
    }
}

}  // namespace cronk
