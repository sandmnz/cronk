#include "core/keys.hpp"

#include <map>
#include <sstream>

#include "core/modes.hpp"
#include "core/random.hpp"

namespace cronk {

namespace {

constexpr const char* kPubBegin = "-----BEGIN CRONK PUBLIC KEY-----";
constexpr const char* kPubEnd = "-----END CRONK PUBLIC KEY-----";
constexpr const char* kPrivBegin = "-----BEGIN CRONK PRIVATE KEY-----";
constexpr const char* kPrivEnd = "-----END CRONK PRIVATE KEY-----";

std::string hex(const mpz_class& v) { return v.get_str(16); }

mpz_class parse_hex(const std::string& s) {
    mpz_class v;
    if (s.empty() || v.set_str(s, 16) != 0) throw CryptoError("Número hexadecimal inválido en la clave.");
    return v;
}

std::string mat_hex(const Mat2& m) {
    return hex(m.a) + "," + hex(m.b) + "," + hex(m.c) + "," + hex(m.d);
}

Mat2 parse_mat(const std::string& s) {
    std::vector<std::string> parts;
    std::stringstream ss(s);
    std::string item;
    while (std::getline(ss, item, ',')) parts.push_back(item);
    if (parts.size() != 4) throw CryptoError("Matriz inválida en la clave.");
    return {parse_hex(parts[0]), parse_hex(parts[1]), parse_hex(parts[2]), parse_hex(parts[3])};
}

std::string trim(std::string s) {
    while (!s.empty() && (s.back() == '\r' || s.back() == ' ' || s.back() == '\n')) s.pop_back();
    std::size_t i = 0;
    while (i < s.size() && s[i] == ' ') ++i;
    return s.substr(i);
}

// "campo: valor" entre las líneas BEGIN y END indicadas.
std::map<std::string, std::string> read_fields(const std::string& text, const char* begin,
                                               const char* end) {
    std::map<std::string, std::string> f;
    std::stringstream ss(text);
    std::string line;
    bool inside = false, closed = false;
    while (std::getline(ss, line)) {
        line = trim(line);
        if (line == begin) {
            inside = true;
            continue;
        }
        if (line == end) {
            closed = inside;
            break;
        }
        if (!inside || line.empty() || line[0] == '#') continue;
        auto colon = line.find(':');
        if (colon == std::string::npos) throw CryptoError("Línea inválida en la clave: " + line);
        f[trim(line.substr(0, colon))] = trim(line.substr(colon + 1));
    }
    if (!closed) throw CryptoError("El archivo no es una clave de Cronk.");
    return f;
}

const std::string& need(const std::map<std::string, std::string>& f, const std::string& k) {
    auto it = f.find(k);
    if (it == f.end()) throw CryptoError("Falta el campo '" + k + "' en la clave.");
    return it->second;
}

void write_public_fields(std::ostringstream& s, const PublicKey& k) {
    s << "version: 1\n";
    s << "nombre: " << k.label << "\n";
    s << "perfil: " << k.params.profile << "\n";
    s << "huella: " << k.fingerprint_text() << "\n";
    s << "p: " << hex(k.params.p) << "\n";
    s << "q: " << hex(k.params.q) << "\n";
    s << "g: " << mat_hex(k.params.g) << "\n";
    s << "y: " << mat_hex(k.y) << "\n";
}

PublicKey read_public_fields(const std::map<std::string, std::string>& f) {
    if (need(f, "version") != "1") throw CryptoError("Versión de clave no soportada.");
    PublicKey k;
    auto it = f.find("nombre");
    k.label = it == f.end() ? "" : it->second;
    k.params.profile = need(f, "perfil");
    k.params.p = parse_hex(need(f, "p"));
    k.params.q = parse_hex(need(f, "q"));
    k.params.g = parse_mat(need(f, "g"));
    k.y = parse_mat(need(f, "y"));
    std::string why;
    if (!k.params.validate(&why)) throw CryptoError("Parámetros de la clave inválidos: " + why);
    if (!MatrixGroup(k.params).is_valid_element(k.y))
        throw CryptoError("La matriz pública Y no pertenece al grupo.");
    return k;
}

}  // namespace

Bytes PublicKey::canonical_bytes() const {
    MatrixGroup grp(params);
    std::size_t n = params.element_bytes();
    Bytes out;
    put_u16(out, static_cast<std::uint16_t>(n));
    for (const mpz_class* v : {&params.p, &params.q}) {
        Bytes b = mpz_to_bytes(*v, n);
        out.insert(out.end(), b.begin(), b.end());
    }
    for (const Mat2* m : {&params.g, &y}) {
        Bytes b = grp.encode(*m);
        out.insert(out.end(), b.begin(), b.end());
    }
    return out;
}

Bytes PublicKey::fingerprint() const {
    Block d = OwnHash().update("Cronk/huella").update(canonical_bytes()).finish();
    return Bytes(d.begin(), d.begin() + 8);
}

std::string PublicKey::fingerprint_text() const {
    std::string h = to_hex(fingerprint());
    return h.substr(0, 4) + "-" + h.substr(4, 4) + "-" + h.substr(8, 4) + "-" + h.substr(12, 4);
}

std::string PublicKey::serialize() const {
    std::ostringstream s;
    s << kPubBegin << "\n";
    write_public_fields(s, *this);
    s << kPubEnd << "\n";
    return s.str();
}

PublicKey PublicKey::parse(const std::string& text) {
    return read_public_fields(read_fields(text, kPubBegin, kPubEnd));
}

std::string PrivateKey::serialize() const {
    std::ostringstream s;
    s << kPrivBegin << "\n";
    s << "# Clave PRIVADA de Cronk. No la compartas: quien la tenga puede leer tus mensajes.\n";
    write_public_fields(s, pub);
    s << "x: " << hex(x) << "\n";
    s << kPrivEnd << "\n";
    return s.str();
}

PrivateKey PrivateKey::parse(const std::string& text) {
    auto f = read_fields(text, kPrivBegin, kPrivEnd);
    PrivateKey k;
    k.pub = read_public_fields(f);
    k.x = parse_hex(need(f, "x"));
    if (k.x <= 0 || k.x >= k.pub.params.q) throw CryptoError("Secreto x fuera de rango.");
    if (MatrixGroup(k.pub.params).g_pow(k.x) != k.pub.y)
        throw CryptoError("La clave privada no corresponde a su parte pública.");
    return k;
}

PrivateKey generate_keypair(const GroupParams& params, const std::string& label) {
    PrivateKey k;
    k.pub.params = params;
    k.pub.label = label;
    // x en [2, q − 1]: x = 1 haría Y = G y revelaría el secreto a simple vista.
    k.x = random_range(2, params.q - 1);
    k.pub.y = MatrixGroup(params).g_pow(k.x);
    return k;
}

KeyKind detect_key_kind(const std::string& text) {
    if (text.find(kPrivBegin) != std::string::npos) return KeyKind::Private;
    if (text.find(kPubBegin) != std::string::npos) return KeyKind::Public;
    return KeyKind::Unknown;
}

}  // namespace cronk
