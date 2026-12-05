// Pruebas unitarias del núcleo de Cronk. Ejecutar: ctest, o ./cronk-tests [filtro]
#include <bit>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "check.hpp"
#include "core/base64.hpp"
#include "core/cryptor.hpp"
#include "core/random.hpp"

using namespace cronk;

namespace {

const GroupParams& test_params() {
    static const GroupParams p = builtin_profile("pruebas");
    return p;
}

const PrivateKey& alice() {
    static const PrivateKey k = generate_keypair(test_params(), "alicia");
    return k;
}

const PrivateKey& bob() {
    static const PrivateKey k = generate_keypair(test_params(), "bob");
    return k;
}

Block block_from(std::uint64_t seed) {
    SplitMix64 r(seed);
    Block b;
    for (auto& x : b) x = static_cast<std::uint8_t>(r.next());
    return b;
}

int bit_distance(const Block& a, const Block& b) {
    int d = 0;
    for (std::size_t i = 0; i < kBlockSize; ++i) d += std::popcount(static_cast<unsigned>(a[i] ^ b[i]));
    return d;
}

Bytes sample_data(std::size_t n, std::uint64_t seed = 7) {
    SplitMix64 r(seed);
    Bytes b(n);
    for (auto& x : b) x = static_cast<std::uint8_t>(r.next());
    return b;
}

}  // namespace

// ------------------------------------------------------------------------------ bytes

TEST("hex: ida y vuelta y errores") {
    Bytes b{0x00, 0x7f, 0xff, 0x10};
    CHECK(to_hex(b) == "007fff10");
    CHECK(from_hex("007FFF10") == b);
    CHECK_THROWS(from_hex("abc"));
    CHECK_THROWS(from_hex("zz"));
}

TEST("base64: vectores del RFC 4648") {
    auto enc = [](const std::string& s) { return base64_encode(Bytes(s.begin(), s.end())); };
    CHECK(enc("") == "");
    CHECK(enc("f") == "Zg==");
    CHECK(enc("fo") == "Zm8=");
    CHECK(enc("foo") == "Zm9v");
    CHECK(enc("foobar") == "Zm9vYmFy");
    for (std::size_t n = 0; n < 40; ++n) CHECK(base64_decode(base64_encode(sample_data(n))) == sample_data(n));
    CHECK_THROWS(base64_decode("Zm9v!"));
    CHECK_THROWS(base64_decode("Z"));
}

// ------------------------------------------------------------------------------ grupo

TEST("matrices: el ejemplo a mano de la exposición (2×2 mod 11)") {
    MatrixGroup grp(builtin_profile("mano"));
    Mat2 a = grp.g_pow(2), b = grp.g_pow(3);
    CHECK(a == (Mat2{3, 1, 3, 4}));
    CHECK(b == (Mat2{3, 4, 1, 7}));
    CHECK(grp.pow(b, 2) == grp.pow(a, 3));
    CHECK(grp.pow(b, 2) == (Mat2{2, 7, 10, 9}));
    CHECK(grp.g_pow(120) == Mat2::identity());
    for (int k = 1; k < 120; ++k) CHECK(grp.g_pow(k) != Mat2::identity());
}

TEST("parámetros: todos los perfiles incluidos son válidos") {
    for (const char* const* n = builtin_profile_names(); *n; ++n) {
        std::string why;
        GroupParams p = builtin_profile(*n);
        CHECK(p.validate(&why));
        if (!why.empty()) std::cerr << "  " << *n << ": " << why << "\n";
        CHECK(mpz_sizeinbase(p.q.get_mpz_t(), 2) == 256);
    }
    CHECK(builtin_profile("p1536").p_bits() == 1536);
    CHECK(builtin_profile("p1024").p_bits() == 1024);
    CHECK(builtin_profile("p512").p_bits() == 512);
    CHECK(test_params().validate());
    CHECK_THROWS(builtin_profile("nada"));
}

TEST("parámetros: validate rechaza p compuesto, q que no divide a p+1 y G identidad") {
    GroupParams p = test_params();
    GroupParams bad = p;
    bad.p += 2;
    CHECK(!bad.validate());
    bad = p;
    bad.g = Mat2::identity();
    CHECK(!bad.validate());
    bad = p;
    mpz_nextprime(bad.q.get_mpz_t(), p.q.get_mpz_t());
    CHECK(!bad.validate());
}

TEST("parámetros: generate_params produce parámetros válidos") {
    GroupParams g = generate_params(96, 48, "x");
    CHECK(g.validate());
    CHECK(g.p_bits() == 96);
}

TEST("grupo: Diffie-Hellman con matrices da el mismo secreto a ambos lados") {
    MatrixGroup grp(test_params());
    for (int i = 0; i < 10; ++i) {
        mpz_class a = random_range(2, test_params().q - 1), b = random_range(2, test_params().q - 1);
        Mat2 ga = grp.g_pow(a), gb = grp.g_pow(b);
        CHECK(grp.pow(gb, a) == grp.pow(ga, b));
        CHECK(grp.is_valid_element(ga));
    }
}

TEST("grupo: is_valid_element rechaza identidad, fuera de rango y fuera del subgrupo") {
    MatrixGroup grp(test_params());
    CHECK(!grp.is_valid_element(Mat2::identity()));
    Mat2 big = grp.g_pow(5);
    big.a += test_params().p;
    CHECK(!grp.is_valid_element(big));
    CHECK(!grp.is_valid_element(Mat2{1, 1, 0, 1}));  // no conmuta con G / orden distinto
}

TEST("grupo: codificar y decodificar matrices") {
    MatrixGroup grp(builtin_profile("p1536"));
    Mat2 m = grp.g_pow(123456789);
    Bytes e = grp.encode(m);
    CHECK(e.size() == 4 * 192);
    CHECK(grp.decode(e.data()) == m);
}

// ------------------------------------------------------------------------------ claves

TEST("claves: serializar y leer públicas y privadas") {
    PrivateKey k = generate_keypair(builtin_profile("p1024"), "bob");
    PrivateKey k2 = PrivateKey::parse(k.serialize());
    CHECK(k2.x == k.x);
    CHECK(k2.pub.y == k.pub.y);
    CHECK(k2.pub.label == "bob");
    PublicKey p = PublicKey::parse(k.pub.serialize());
    CHECK(p.fingerprint() == k.pub.fingerprint());
    CHECK(detect_key_kind(k.serialize()) == KeyKind::Private);
    CHECK(detect_key_kind(k.pub.serialize()) == KeyKind::Public);
    CHECK(detect_key_kind("hola") == KeyKind::Unknown);
}

TEST("claves: rechaza claves manipuladas") {
    PrivateKey k = generate_keypair(test_params(), "bob");
    std::string pub = k.pub.serialize();
    std::string y_line = "y: " + k.pub.y.a.get_str(16);
    std::string tampered = pub;
    tampered.replace(tampered.find(y_line), y_line.size(), "y: 1");
    CHECK_THROWS(PublicKey::parse(tampered));
    CHECK_THROWS(PublicKey::parse("-----BEGIN CRONK PUBLIC KEY-----\nversion: 1\n"));
    PrivateKey other = generate_keypair(test_params(), "eva");
    std::string mixed = k.serialize();
    std::string x_line = "x: " + k.x.get_str(16);
    mixed.replace(mixed.find(x_line), x_line.size(), "x: " + other.x.get_str(16));
    CHECK_THROWS(PrivateKey::parse(mixed));
}

TEST("claves: huellas distintas para claves distintas") {
    CHECK(alice().pub.fingerprint() != bob().pub.fingerprint());
    CHECK(alice().pub.fingerprint_text().size() == 19);
}

// ------------------------------------------------------------------------------ S-box

TEST("S-box de Cronk: óptima, biyectiva y reproducible") {
    SBox s = SBox::cronk();
    CHECK(s.differential_uniformity() == 4);
    CHECK(s.linearity() == 8);
    CHECK(s.min_degree() == 3);
    CHECK(s.fixed_points() == 0);
    CHECK(s.opposite_fixed_points() == 0);
    for (int x = 0; x < 16; ++x) CHECK(s.invert(s.apply(x)) == x);
    CHECK(SBox::search(0x43726F6E6BULL).table() == s.table());
}

TEST("S-box: métricas de casos conocidos") {
    SBox identity({0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15});
    CHECK(identity.differential_uniformity() == 16);
    CHECK(identity.linearity() == 16);
    CHECK(!identity.is_optimal());
    SBox present({0xC, 5, 6, 0xB, 9, 0, 0xA, 0xD, 3, 0xE, 0xF, 8, 4, 7, 1, 2});
    CHECK(present.differential_uniformity() == 4);
    CHECK(present.linearity() == 8);
    CHECK_THROWS(SBox({0, 0, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15}));
}

// ------------------------------------------------------------------------------ motor

TEST("matriz H: invertible, difusora y reproducible") {
    const BinaryMatrix& h = RoundEngine::cronk().h();
    CHECK(h.min_column_weight() >= 44);
    for (std::uint64_t s = 0; s < 50; ++s) {
        Block x = block_from(s);
        CHECK(h.mul_inverse(h.mul(x)) == x);
        CHECK(h.mul(h.mul_inverse(x)) == x);
    }
    Block zero{};
    CHECK(h.mul(zero) == zero);  // es lineal
    CHECK(BinaryMatrix::generate(0x43726F6E6B48ULL).rows() == h.rows());
}

TEST("motor: cifrar y descifrar bloques") {
    const RoundEngine& e = RoundEngine::cronk();
    CHECK(e.rounds() == 8);
    for (std::uint64_t s = 0; s < 100; ++s) {
        KeySchedule ks = e.expand_key(block_from(1000 + s));
        Block p = block_from(s);
        CHECK(e.decrypt(e.encrypt(p, ks), ks) == p);
        CHECK(e.encrypt(p, ks) != p);
    }
}

TEST("motor: efecto avalancha (cambiar 1 bit cambia ~la mitad)") {
    const RoundEngine& e = RoundEngine::cronk();
    KeySchedule ks = e.expand_key(block_from(42));
    long total = 0, samples = 0;
    for (std::uint64_t s = 0; s < 64; ++s)
        for (int bit = 0; bit < 128; bit += 7) {
            Block p = block_from(s), q = p;
            q[bit / 8] ^= static_cast<std::uint8_t>(0x80 >> (bit % 8));
            total += bit_distance(e.encrypt(p, ks), e.encrypt(q, ks));
            ++samples;
        }
    double mean = double(total) / samples;
    CHECK(mean > 60 && mean < 68);
    // También con la clave: 1 bit distinto en la clave cambia ~la mitad del cifrado.
    Block k = block_from(9), k2 = k;
    k2[0] ^= 1;
    int d = bit_distance(e.encrypt(block_from(1), e.expand_key(k)), e.encrypt(block_from(1), e.expand_key(k2)));
    CHECK(d > 40 && d < 88);
}

TEST("motor: las subclaves son todas distintas") {
    KeySchedule ks = RoundEngine::cronk().expand_key(Block{});
    for (std::size_t i = 0; i < ks.size(); ++i)
        for (std::size_t j = i + 1; j < ks.size(); ++j) CHECK(ks[i] != ks[j]);
}

// ------------------------------------------------------------------------------ modos

TEST("resumen propio: determinista y sensible a cada byte y al largo") {
    Bytes m = sample_data(100);
    CHECK(OwnHash::digest(m) == OwnHash::digest(m));
    Bytes m2 = m;
    m2[50] ^= 1;
    CHECK(bit_distance(OwnHash::digest(m), OwnHash::digest(m2)) > 40);
    CHECK(OwnHash::digest(Bytes{}) != OwnHash::digest(Bytes{0}));
    CHECK(OwnHash::digest(Bytes(15, 0)) != OwnHash::digest(Bytes(16, 0)));
    OwnHash h;
    h.update(m.data(), 30).update(m.data() + 30, 70);
    CHECK(h.finish() == OwnHash::digest(m));
}

TEST("CBC: ida y vuelta en todos los largos alrededor del bloque") {
    const RoundEngine& e = RoundEngine::cronk();
    Block key = block_from(5), iv = block_from(6);
    for (std::size_t n : {0, 1, 15, 16, 17, 31, 32, 33, 1000}) {
        Bytes data = sample_data(n);
        CbcEncryptor enc(e, key, iv);
        Bytes c = enc.update(data.data(), data.size());
        Bytes tail = enc.finish();
        c.insert(c.end(), tail.begin(), tail.end());
        CHECK(c.size() == (n / 16 + 1) * 16);
        CbcDecryptor dec(e, key, iv);
        Bytes p = dec.update(c.data(), c.size());
        Bytes last = dec.finish();
        p.insert(p.end(), last.begin(), last.end());
        CHECK(p == data);
    }
}

TEST("CBC: bloques iguales se cifran distinto") {
    const RoundEngine& e = RoundEngine::cronk();
    Bytes data(64, 'A');
    CbcEncryptor enc(e, block_from(1), block_from(2));
    Bytes c = enc.update(data.data(), data.size());
    CHECK(!std::equal(c.begin(), c.begin() + 16, c.begin() + 16));
}

TEST("CBC-MAC: cambia con cualquier byte y exige la longitud anunciada") {
    const RoundEngine& e = RoundEngine::cronk();
    Bytes data = sample_data(50);
    auto tag = [&](const Bytes& d) {
        CbcMac m(e, block_from(3));
        m.begin(d.size());
        m.update(d);
        return m.finish();
    };
    Block t = tag(data);
    for (std::size_t i = 0; i < data.size(); i += 7) {
        Bytes d = data;
        d[i] ^= 0x40;
        CHECK(tag(d) != t);
    }
    CbcMac m(e, block_from(3));
    m.begin(10);
    m.update(data.data(), 9);
    CHECK_THROWS(m.finish());
}

// ------------------------------------------------------------------------------ cifrado

TEST("cifrado: bytes de cualquier largo, ida y vuelta") {
    Cryptor c;
    for (std::size_t n : {0, 1, 13, 14, 15, 16, 17, 100, 4096, 70000}) {
        Bytes data = sample_data(n, n);
        Bytes box = c.encrypt_bytes(bob().pub, data, "datos.bin");
        DecryptedBytes r = c.decrypt_bytes(bob(), box);
        CHECK(r.data == data);
        CHECK(r.name == "datos.bin");
    }
}

TEST("cifrado: el mismo mensaje da cifrados distintos") {
    Cryptor c;
    CHECK(c.encrypt_bytes(bob().pub, Bytes{1, 2, 3}) != c.encrypt_bytes(bob().pub, Bytes{1, 2, 3}));
}

TEST("cifrado: texto UTF-8 con prefijo CRONK1:") {
    Cryptor c;
    std::string msg = "Criptografía: ñandú, 漢字 y 🧩";
    std::string armored = c.encrypt_text(bob().pub, msg);
    CHECK(armored.rfind("CRONK1:", 0) == 0);
    CHECK(Cryptor::looks_encrypted("  \n" + armored));
    CHECK(!Cryptor::looks_encrypted(msg));
    CHECK(c.decrypt_text(bob(), armored) == msg);
    CHECK(c.decrypt_text(bob(), "  " + armored + "\n") == msg);
}

TEST("cifrado: otra clave privada no puede descifrar") {
    Cryptor c;
    Bytes box = c.encrypt_bytes(bob().pub, Bytes{1, 2, 3});
    CHECK_THROWS(c.decrypt_bytes(alice(), box));
}

TEST("cifrado: cualquier byte modificado se detecta") {
    Cryptor c;
    Bytes box = c.encrypt_bytes(bob().pub, sample_data(40), "x");
    for (std::size_t i = 0; i < box.size(); ++i) {
        Bytes t = box;
        t[i] ^= 0x01;
        CHECK_THROWS(c.decrypt_bytes(bob(), t));
    }
}

TEST("cifrado: contenedores truncados o basura se rechazan") {
    Cryptor c;
    Bytes box = c.encrypt_bytes(bob().pub, sample_data(40));
    for (std::size_t cut : {0, 3, 16, 40, 60}) CHECK_THROWS(c.decrypt_bytes(bob(), Bytes(box.begin(), box.begin() + cut)));
    CHECK_THROWS(c.decrypt_bytes(bob(), Bytes(box.begin(), box.end() - 1)));
    CHECK_THROWS(c.decrypt_bytes(bob(), sample_data(200)));
    CHECK_THROWS(c.decrypt_text(bob(), "CRONK1:%%%"));
    CHECK_THROWS(c.decrypt_text(bob(), "hola"));
}

TEST("cifrado: el nombre guardado no puede salir de la carpeta") {
    Cryptor c;
    Bytes box = c.encrypt_bytes(bob().pub, Bytes{1}, "../../etc/passwd");
    CHECK(c.decrypt_bytes(bob(), box).name == "passwd");
}

TEST("cifrado: la traza tiene los pasos esperados") {
    Cryptor c;
    Trace t;
    std::string armored = c.encrypt_text(bob().pub, "Hola", &t);
    CHECK(t.size() == 7);
    CHECK(t[5].values.size() == 2 + 8 + 1);  // entrada, ⊕K0, 8 rondas, resultado
    Trace d;
    c.decrypt_text(bob(), armored, &d);
    CHECK(d.size() == 5);
}

TEST("archivos: cifrar, descifrar, cancelar y no pisar") {
    namespace fs = std::filesystem;
    fs::path dir = fs::temp_directory_path() / ("cronk-test-" + to_hex(random_bytes(4)));
    fs::create_directories(dir / "out");
    Bytes data = sample_data(200000);
    {
        std::ofstream f(dir / "foto.jpg", std::ios::binary);
        f.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    }
    Cryptor c;
    std::uint64_t last = 0;
    c.encrypt_file(bob().pub, dir / "foto.jpg", dir / "foto.jpg.crnk",
                   [&](std::uint64_t done, std::uint64_t total) {
                       CHECK(done >= last && done <= total);
                       last = done;
                   });
    CHECK(last == data.size());
    fs::path out = c.decrypt_file(bob(), dir / "foto.jpg.crnk", dir / "out");
    CHECK(out.filename() == "foto.jpg");
    {
        // Cerrar antes de borrar la carpeta: Windows no permite borrar archivos abiertos.
        std::ifstream f(out, std::ios::binary);
        Bytes back((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        CHECK(back == data);
    }
    fs::path again = c.decrypt_file(bob(), dir / "foto.jpg.crnk", dir / "out");
    CHECK(again.filename() == "foto (1).jpg");

    CHECK_THROWS(c.encrypt_file(bob().pub, dir / "foto.jpg", dir / "cancelado.crnk", {}, [] { return true; }));
    CHECK(!fs::exists(dir / "cancelado.crnk"));
    CHECK(!fs::exists(dir / "cancelado.crnk.part"));
    CHECK_THROWS(c.decrypt_file(alice(), dir / "foto.jpg.crnk", dir / "out"));
    int files = 0;
    for (auto& e : fs::directory_iterator(dir / "out")) files += e.is_regular_file();
    CHECK(files == 2);  // el intento fallido no dejó restos
    fs::remove_all(dir);
}

TEST("perfil recomendado: ida y vuelta con p de 1536 bits") {
    PrivateKey k = generate_keypair(builtin_profile("p1536"), "real");
    Cryptor c;
    CHECK(c.decrypt_text(k, c.encrypt_text(k.pub, "mensaje")) == "mensaje");
}

int main(int argc, char** argv) {
    return check::run_all(argc > 1 ? argv[1] : "");
}
