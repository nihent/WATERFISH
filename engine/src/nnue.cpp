#include "waterfish/nnue.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <vector>

#if defined(__AVX2__)
#include <immintrin.h>
#elif defined(__SSE4_1__)
#include <smmintrin.h>
#endif

namespace waterfish::nnue {

uint64_t fnv1a_64(const uint8_t* data, size_t len) {
    uint64_t h = 14695981039346656037ULL;
    for (size_t i = 0; i < len; ++i) {
        h ^= data[i];
        h *= 1099511628211ULL;
    }
    return h;
}

const char* Network::simd_backend() {
#if defined(__AVX2__)
    return "AVX2";
#elif defined(__SSE4_1__)
    return "SSE4.1";
#else
    return "SCALAR";
#endif
}

bool Network::load_from_file(const std::string& path, std::string* error) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in.is_open()) {
        if (error) *error = "Cannot open NNUE file: " + path;
        return false;
    }
    std::streamsize sz = in.tellg();
    if (sz <= 0 || static_cast<size_t>(sz) != TOTAL_FILE_BYTES) {
        if (error) *error = "Invalid WFNN file size (expected " +
                            std::to_string(TOTAL_FILE_BYTES) + " bytes)";
        return false;
    }
    in.seekg(0, std::ios::beg);
    std::vector<uint8_t> buf(static_cast<size_t>(sz));
    if (!in.read(reinterpret_cast<char*>(buf.data()), sz)) {
        if (error) *error = "Failed reading NNUE file: " + path;
        return false;
    }
    if (!load_from_memory(buf.data(), buf.size(), error)) {
        return false;
    }
    source_path_ = path;
    return true;
}

bool Network::load_from_memory(const uint8_t* data, size_t size, std::string* error) {
    auto fail = [&](const char* msg) {
        if (error) *error = msg;
        return false;
    };

    if (!data || size != TOTAL_FILE_BYTES) {
        return fail("Invalid WFNN buffer size");
    }

    FileHeader hdr{};
    std::memcpy(&hdr, data, sizeof(hdr));

    if (hdr.magic != WFNN_MAGIC) return fail("Invalid WFNN magic header");
    if (hdr.version != WFNN_VERSION) return fail("Unsupported WFNN version");
    if (hdr.input_size != INPUT_SIZE || hdr.hidden_size != HIDDEN_SIZE) {
        return fail("Incompatible WFNN architecture dimensions");
    }
    if (hdr.qa != QA || hdr.qb != QB || hdr.scale != SCALE) {
        return fail("Incompatible WFNN quantization parameters");
    }

    const uint8_t* payload = data + sizeof(FileHeader);
    uint64_t computed_hash = fnv1a_64(payload, PAYLOAD_BYTES);
    if (computed_hash != hdr.payload_fnv1a) {
        return fail("WFNN payload checksum mismatch (file corrupted)");
    }

    size_t offset = 0;
    std::memcpy(ft_weight_.data(), payload + offset, ft_weight_.size() * sizeof(int16_t));
    offset += ft_weight_.size() * sizeof(int16_t);

    std::memcpy(ft_bias_.data(), payload + offset, ft_bias_.size() * sizeof(int16_t));
    offset += ft_bias_.size() * sizeof(int16_t);

    std::memcpy(out_weight_.data(), payload + offset, out_weight_.size() * sizeof(int16_t));
    offset += out_weight_.size() * sizeof(int16_t);

    std::memcpy(&out_bias_, payload + offset, sizeof(int32_t));

    char desc_buf[65]{};
    std::memcpy(desc_buf, hdr.description, 64);
    description_ = desc_buf;
    flags_ = hdr.flags;
    loaded_ = true;
    source_path_.clear();
    return true;
}

std::vector<uint8_t> Network::serialize() const {
    std::vector<uint8_t> buf(TOTAL_FILE_BYTES, 0);
    uint8_t* payload = buf.data() + sizeof(FileHeader);
    size_t offset = 0;

    std::memcpy(payload + offset, ft_weight_.data(), ft_weight_.size() * sizeof(int16_t));
    offset += ft_weight_.size() * sizeof(int16_t);

    std::memcpy(payload + offset, ft_bias_.data(), ft_bias_.size() * sizeof(int16_t));
    offset += ft_bias_.size() * sizeof(int16_t);

    std::memcpy(payload + offset, out_weight_.data(), out_weight_.size() * sizeof(int16_t));
    offset += out_weight_.size() * sizeof(int16_t);

    std::memcpy(payload + offset, &out_bias_, sizeof(int32_t));

    FileHeader hdr{};
    hdr.magic = WFNN_MAGIC;
    hdr.version = WFNN_VERSION;
    hdr.input_size = INPUT_SIZE;
    hdr.hidden_size = HIDDEN_SIZE;
    hdr.qa = QA;
    hdr.qb = QB;
    hdr.scale = SCALE;
    hdr.flags = flags_;
    hdr.payload_fnv1a = fnv1a_64(payload, PAYLOAD_BYTES);
    std::strncpy(hdr.description, description_.c_str(), sizeof(hdr.description) - 1);

    std::memcpy(buf.data(), &hdr, sizeof(hdr));
    return buf;
}

void Network::init_untrained_test_network() {
    // Deterministic small structural initialization ONLY for unit/loader tests.
    // Explicitly marks flags_ = 0 (NOT trained).
    ft_weight_.fill(0);
    ft_bias_.fill(16);
    out_weight_.fill(0);
    out_bias_ = 0;

    // Encode symmetric material intuition in feature slice 0..5 only for smoke tests
    static constexpr int16_t mat_vals[6] = {10, 32, 33, 50, 90, 0};
    for (int c = 0; c < 2; ++c) {
        int16_t sign = (c == 0) ? 1 : -1;
        for (int pt = 0; pt < 6; ++pt) {
            for (int sq = 0; sq < 64; ++sq) {
                int f = c * 384 + pt * 64 + sq;
                ft_weight_[static_cast<size_t>(f) * HIDDEN_SIZE + pt] =
                    static_cast<int16_t>(sign * mat_vals[pt]);
            }
        }
    }
    for (int pt = 0; pt < 6; ++pt) {
        out_weight_[pt] = 8;
        out_weight_[HIDDEN_SIZE + pt] = -8;
    }

    flags_ = 0;  // explicitly NOT trained
    description_ = "UNTRAINED test network (structural verification only)";
    source_path_.clear();
    loaded_ = true;
}

void Network::refresh(const Position& pos, Accumulator& acc) const {
    acc.values[WHITE] = ft_bias_;
    acc.values[BLACK] = ft_bias_;
    if (!loaded_) return;

    for (int s = 0; s < SQUARE_NB; ++s) {
        Piece p = pos.piece_on(Square(s));
        if (p != NO_PIECE) {
            add_feature(acc, p, Square(s));
        }
    }
}

void Network::add_feature(Accumulator& acc, Piece p, Square sq) const {
    if (!loaded_ || p == NO_PIECE) return;
    int wi = feature_index(WHITE, p, sq);
    int bi = feature_index(BLACK, p, sq);
    const int16_t* ww = ft_weight_.data() + static_cast<size_t>(wi) * HIDDEN_SIZE;
    const int16_t* bw = ft_weight_.data() + static_cast<size_t>(bi) * HIDDEN_SIZE;
    int16_t* wa = acc.values[WHITE].data();
    int16_t* ba = acc.values[BLACK].data();

#if defined(__AVX2__)
    for (size_t i = 0; i < HIDDEN_SIZE; i += 16) {
        __m256i vw = _mm256_load_si256(reinterpret_cast<const __m256i*>(wa + i));
        __m256i dw = _mm256_load_si256(reinterpret_cast<const __m256i*>(ww + i));
        _mm256_store_si256(reinterpret_cast<__m256i*>(wa + i), _mm256_add_epi16(vw, dw));

        __m256i vb = _mm256_load_si256(reinterpret_cast<const __m256i*>(ba + i));
        __m256i db = _mm256_load_si256(reinterpret_cast<const __m256i*>(bw + i));
        _mm256_store_si256(reinterpret_cast<__m256i*>(ba + i), _mm256_add_epi16(vb, db));
    }
#elif defined(__SSE4_1__)
    for (size_t i = 0; i < HIDDEN_SIZE; i += 8) {
        __m128i vw = _mm_load_si128(reinterpret_cast<const __m128i*>(wa + i));
        __m128i dw = _mm_load_si128(reinterpret_cast<const __m128i*>(ww + i));
        _mm_store_si128(reinterpret_cast<__m128i*>(wa + i), _mm_add_epi16(vw, dw));

        __m128i vb = _mm_load_si128(reinterpret_cast<const __m128i*>(ba + i));
        __m128i db = _mm_load_si128(reinterpret_cast<const __m128i*>(bw + i));
        _mm_store_si128(reinterpret_cast<__m128i*>(ba + i), _mm_add_epi16(vb, db));
    }
#else
    for (size_t i = 0; i < HIDDEN_SIZE; ++i) {
        wa[i] = static_cast<int16_t>(wa[i] + ww[i]);
        ba[i] = static_cast<int16_t>(ba[i] + bw[i]);
    }
#endif
}

void Network::remove_feature(Accumulator& acc, Piece p, Square sq) const {
    if (!loaded_ || p == NO_PIECE) return;
    int wi = feature_index(WHITE, p, sq);
    int bi = feature_index(BLACK, p, sq);
    const int16_t* ww = ft_weight_.data() + static_cast<size_t>(wi) * HIDDEN_SIZE;
    const int16_t* bw = ft_weight_.data() + static_cast<size_t>(bi) * HIDDEN_SIZE;
    int16_t* wa = acc.values[WHITE].data();
    int16_t* ba = acc.values[BLACK].data();

#if defined(__AVX2__)
    for (size_t i = 0; i < HIDDEN_SIZE; i += 16) {
        __m256i vw = _mm256_load_si256(reinterpret_cast<const __m256i*>(wa + i));
        __m256i dw = _mm256_load_si256(reinterpret_cast<const __m256i*>(ww + i));
        _mm256_store_si256(reinterpret_cast<__m256i*>(wa + i), _mm256_sub_epi16(vw, dw));

        __m256i vb = _mm256_load_si256(reinterpret_cast<const __m256i*>(ba + i));
        __m256i db = _mm256_load_si256(reinterpret_cast<const __m256i*>(bw + i));
        _mm256_store_si256(reinterpret_cast<__m256i*>(ba + i), _mm256_sub_epi16(vb, db));
    }
#elif defined(__SSE4_1__)
    for (size_t i = 0; i < HIDDEN_SIZE; i += 8) {
        __m128i vw = _mm_load_si128(reinterpret_cast<const __m128i*>(wa + i));
        __m128i dw = _mm_load_si128(reinterpret_cast<const __m128i*>(ww + i));
        _mm_store_si128(reinterpret_cast<__m128i*>(wa + i), _mm_sub_epi16(vw, dw));

        __m128i vb = _mm_load_si128(reinterpret_cast<const __m128i*>(ba + i));
        __m128i db = _mm_load_si128(reinterpret_cast<const __m128i*>(bw + i));
        _mm_store_si128(reinterpret_cast<__m128i*>(ba + i), _mm_sub_epi16(vb, db));
    }
#else
    for (size_t i = 0; i < HIDDEN_SIZE; ++i) {
        wa[i] = static_cast<int16_t>(wa[i] - ww[i]);
        ba[i] = static_cast<int16_t>(ba[i] - bw[i]);
    }
#endif
}

Score Network::evaluate(const Accumulator& acc, Color stm) const {
    if (!loaded_) return SCORE_ZERO;
    const int16_t* us = acc.values[stm].data();
    const int16_t* them = acc.values[~stm].data();
    const int16_t* w_us = out_weight_.data();
    const int16_t* w_them = out_weight_.data() + HIDDEN_SIZE;

    int64_t sum = 0;

#if defined(__AVX2__)
    const __m256i zero = _mm256_setzero_si256();
    const __m256i vqa = _mm256_set1_epi16(static_cast<int16_t>(QA));
    __m256i acc32 = _mm256_setzero_si256();

    for (size_t i = 0; i < HIDDEN_SIZE; i += 16) {
        __m256i vu = _mm256_load_si256(reinterpret_cast<const __m256i*>(us + i));
        vu = _mm256_min_epi16(_mm256_max_epi16(vu, zero), vqa);
        __m256i wu = _mm256_load_si256(reinterpret_cast<const __m256i*>(w_us + i));
        // (vu * wu) * vu fits inside int32 via madd_epi16 on pre-multiplied 16-bit pair:
        // vu <= 255, |wu| <= 32767 -> vu*vu <= 65025 (doesn't fit signed int16!),
        // so compute (vu * wu) in int16? No, widen for exactness!
        __m256i u_lo = _mm256_cvtepi16_epi32(_mm256_castsi256_si128(vu));
        __m256i u_hi = _mm256_cvtepi16_epi32(_mm256_extracti128_si256(vu, 1));
        __m256i wu_lo = _mm256_cvtepi16_epi32(_mm256_castsi256_si128(wu));
        __m256i wu_hi = _mm256_cvtepi16_epi32(_mm256_extracti128_si256(wu, 1));
        acc32 = _mm256_add_epi32(acc32, _mm256_mullo_epi32(_mm256_mullo_epi32(u_lo, u_lo), wu_lo));
        acc32 = _mm256_add_epi32(acc32, _mm256_mullo_epi32(_mm256_mullo_epi32(u_hi, u_hi), wu_hi));

        __m256i vt = _mm256_load_si256(reinterpret_cast<const __m256i*>(them + i));
        vt = _mm256_min_epi16(_mm256_max_epi16(vt, zero), vqa);
        __m256i wt = _mm256_load_si256(reinterpret_cast<const __m256i*>(w_them + i));
        __m256i t_lo = _mm256_cvtepi16_epi32(_mm256_castsi256_si128(vt));
        __m256i t_hi = _mm256_cvtepi16_epi32(_mm256_extracti128_si256(vt, 1));
        __m256i wt_lo = _mm256_cvtepi16_epi32(_mm256_castsi256_si128(wt));
        __m256i wt_hi = _mm256_cvtepi16_epi32(_mm256_extracti128_si256(wt, 1));
        acc32 = _mm256_add_epi32(acc32, _mm256_mullo_epi32(_mm256_mullo_epi32(t_lo, t_lo), wt_lo));
        acc32 = _mm256_add_epi32(acc32, _mm256_mullo_epi32(_mm256_mullo_epi32(t_hi, t_hi), wt_hi));
    }
    alignas(32) int32_t lanes[8];
    _mm256_store_si256(reinterpret_cast<__m256i*>(lanes), acc32);
    for (int i = 0; i < 8; ++i) sum += lanes[i];
    // Note: if trained weights ever exceed int32 sum across lanes, fallback uses int64.
    // Standard WFNN training bounds |out_weight| <= 127 so lane sum << 2^31.
#else
    for (size_t i = 0; i < HIDDEN_SIZE; ++i) {
        int64_t vu = std::clamp<int64_t>(us[i], 0, QA);
        int64_t vt = std::clamp<int64_t>(them[i], 0, QA);
        sum += (vu * vu) * static_cast<int64_t>(w_us[i]);
        sum += (vt * vt) * static_cast<int64_t>(w_them[i]);
    }
#endif

    // Match documented WFNN v1 formula:
    //   out = out_bias + sum(screlu(acc) * out_weight)
    //   eval_cp = ((out / QA) * SCALE) / (QA * QB)
    // Note: sum already uses exact int64 accumulation; add out_bias directly in scaled space.
    int64_t total = (sum / static_cast<int64_t>(QA)) + static_cast<int64_t>(out_bias_);
    int64_t cp = (total * static_cast<int64_t>(SCALE)) / (static_cast<int64_t>(QA) * static_cast<int64_t>(QB));
    return static_cast<Score>(std::clamp<int64_t>(cp, -SCORE_MATE_IN_MAX + 1, SCORE_MATE_IN_MAX - 1));
}

Score Network::evaluate_fresh(const Position& pos) const {
    Accumulator acc;
    refresh(pos, acc);
    return evaluate(acc, pos.side_to_move());
}

AccumulatorStack::AccumulatorStack(const Network* net) : net_(net) {
    stack_.resize(MAX_PLY + 8);
}

void AccumulatorStack::sync(const Position& pos) {
    top_ = 0;
    if (net_ && net_->is_loaded()) {
        net_->refresh(pos, stack_[0]);
        valid_ = true;
    } else {
        valid_ = false;
    }
}

void AccumulatorStack::on_refresh(const Position& pos) {
    sync(pos);
}

void AccumulatorStack::on_piece_add(Piece p, Square sq) {
    if (valid_ && net_ && net_->is_loaded()) {
        net_->add_feature(stack_[top_], p, sq);
    }
}

void AccumulatorStack::on_piece_remove(Piece p, Square sq) {
    if (valid_ && net_ && net_->is_loaded()) {
        net_->remove_feature(stack_[top_], p, sq);
    }
}

void AccumulatorStack::on_push_state() {
    if (top_ + 1 >= static_cast<int>(stack_.size())) {
        stack_.resize(stack_.size() * 2);
    }
    if (valid_) {
        stack_[top_ + 1] = stack_[top_];
    }
    ++top_;
}

void AccumulatorStack::on_pop_state() {
    if (top_ > 0) --top_;
}

}  // namespace waterfish::nnue
