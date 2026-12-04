#include "core/round_engine.hpp"

#include <algorithm>
#include <bit>
#include <stdexcept>

#include "core/random.hpp"

namespace cronk {

namespace {

// Semillas públicas ("nada en la manga"): son las letras de "CronkH", "CronkC" en ASCII.
constexpr std::uint64_t kSeedH = 0x43726F6E6B48ULL;
constexpr std::uint64_t kSeedConstants = 0x43726F6E6B43ULL;
// Una columna con menos de 44 unos (de 128) difundiría poco; las matrices al azar rondan 64.
constexpr int kMinColumnWeight = 44;

using Row = BinaryMatrix::Row;

bool get_bit(const Row& r, int k) { return (r[k >> 6] >> (63 - (k & 63))) & 1; }
void flip_bit(Row& r, int k) { r[k >> 6] ^= 1ULL << (63 - (k & 63)); }

void set_bit(Block& b, int k) { b[k >> 3] |= static_cast<std::uint8_t>(1 << (7 - (k & 7))); }

// Inversa por Gauss-Jordan sobre GF(2); vacío si la matriz es singular.
std::vector<Row> invert(std::vector<Row> m) {
    std::vector<Row> inv(128, Row{0, 0});
    for (int i = 0; i < 128; ++i) flip_bit(inv[i], i);
    for (int c = 0; c < 128; ++c) {
        int pivot = -1;
        for (int r = c; r < 128; ++r)
            if (get_bit(m[r], c)) {
                pivot = r;
                break;
            }
        if (pivot < 0) return {};
        std::swap(m[c], m[pivot]);
        std::swap(inv[c], inv[pivot]);
        for (int r = 0; r < 128; ++r)
            if (r != c && get_bit(m[r], c)) {
                m[r][0] ^= m[c][0], m[r][1] ^= m[c][1];
                inv[r][0] ^= inv[c][0], inv[r][1] ^= inv[c][1];
            }
    }
    return inv;
}

}  // namespace

BinaryMatrix::BinaryMatrix(std::vector<Row> rows, std::vector<Row> inverse_rows)
    : rows_(std::move(rows)),
      forward_(std::make_shared<const Tables>(build_tables(rows_))),
      backward_(std::make_shared<const Tables>(build_tables(inverse_rows))) {}

BinaryMatrix::Tables BinaryMatrix::build_tables(const std::vector<Row>& rows) {
    std::array<Block, 128> columns{};
    for (int i = 0; i < 128; ++i)
        for (int k = 0; k < 128; ++k)
            if (get_bit(rows[i], k)) set_bit(columns[k], i);
    Tables t{};
    for (int j = 0; j < 16; ++j)
        for (int v = 0; v < 256; ++v) {
            Block acc{};
            for (int b = 0; b < 8; ++b)
                if (v & (0x80 >> b)) xor_into(acc, columns[8 * j + b]);
            t[j][v] = acc;
        }
    return t;
}

Block BinaryMatrix::apply(const Tables& t, const Block& x) {
    Block y{};
    for (int j = 0; j < 16; ++j) xor_into(y, t[j][x[j]]);
    return y;
}

int BinaryMatrix::min_column_weight() const {
    int lowest = 128;
    for (int k = 0; k < 128; ++k) {
        int w = 0;
        for (const Row& r : rows_) w += get_bit(r, k);
        lowest = std::min(lowest, w);
    }
    return lowest;
}

BinaryMatrix BinaryMatrix::generate(std::uint64_t seed, unsigned* tries) {
    SplitMix64 rng(seed);
    unsigned n = 0;
    for (;;) {
        ++n;
        std::vector<Row> rows(128);
        for (Row& r : rows) r = {rng.next(), rng.next()};
        std::vector<Row> inv = invert(rows);
        if (inv.empty()) continue;
        BinaryMatrix m(rows, inv);
        if (m.min_column_weight() < kMinColumnWeight) continue;
        if (tries) *tries = n;
        return m;
    }
}

BinaryMatrix BinaryMatrix::cronk() {
    static const BinaryMatrix h = generate(kSeedH);
    return h;
}

// ------------------------------------------------------------------------------- motor

RoundEngine::RoundEngine(SBox sbox, BinaryMatrix h, int rounds)
    : sbox_(sbox), h_(std::move(h)), rounds_(rounds) {
    if (rounds < 1 || rounds > 64) throw std::invalid_argument("Número de rondas fuera de rango.");
    for (int v = 0; v < 256; ++v) {
        byte_sbox_[v] = static_cast<std::uint8_t>(sbox_.apply(v >> 4) << 4 | sbox_.apply(v & 0xF));
        byte_sbox_inv_[v] =
            static_cast<std::uint8_t>(sbox_.invert(v >> 4) << 4 | sbox_.invert(v & 0xF));
    }
    SplitMix64 rng(kSeedConstants);
    constants_.resize(rounds_ + 1);
    for (Block& c : constants_)
        for (std::size_t i = 0; i < kBlockSize; i += 8) {
            std::uint64_t v = rng.next();
            for (int b = 0; b < 8; ++b) c[i + b] = static_cast<std::uint8_t>(v >> (56 - 8 * b));
        }
}

const RoundEngine& RoundEngine::cronk() {
    static const RoundEngine engine(SBox::cronk(), BinaryMatrix::cronk(), kDefaultRounds);
    return engine;
}

Block RoundEngine::substitute(const Block& x) const {
    Block y;
    for (std::size_t i = 0; i < kBlockSize; ++i) y[i] = byte_sbox_[x[i]];
    return y;
}

Block RoundEngine::substitute_inverse(const Block& x) const {
    Block y;
    for (std::size_t i = 0; i < kBlockSize; ++i) y[i] = byte_sbox_inv_[x[i]];
    return y;
}

KeySchedule RoundEngine::expand_key(const Block& key) const {
    KeySchedule ks(rounds_ + 1);
    ks[0] = key;
    for (int r = 1; r <= rounds_; ++r) ks[r] = xor_blocks(h_.mul(substitute(ks[r - 1])), constants_[r]);
    return ks;
}

Block RoundEngine::encrypt(const Block& plain, const KeySchedule& ks) const {
    Block x = xor_blocks(plain, ks[0]);
    for (int r = 1; r <= rounds_; ++r) {
        x = h_.mul(substitute(x));
        xor_into(x, ks[r]);
    }
    return x;
}

Block RoundEngine::decrypt(const Block& cipher, const KeySchedule& ks) const {
    Block x = cipher;
    for (int r = rounds_; r >= 1; --r) {
        xor_into(x, ks[r]);
        x = substitute_inverse(h_.mul_inverse(x));
    }
    xor_into(x, ks[0]);
    return x;
}

std::vector<Block> RoundEngine::trace_encrypt(const Block& plain, const KeySchedule& ks) const {
    std::vector<Block> states{plain};
    Block x = xor_blocks(plain, ks[0]);
    states.push_back(x);
    for (int r = 1; r <= rounds_; ++r) {
        x = h_.mul(substitute(x));
        xor_into(x, ks[r]);
        states.push_back(x);
    }
    return states;
}

}  // namespace cronk
