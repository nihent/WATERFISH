#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>
#include "waterfish/position.h"
#include "waterfish/types.h"

namespace waterfish::nnue {

inline constexpr uint32_t WFNN_MAGIC = 0x4E4E4657U;  // "WFNN" little-endian
inline constexpr uint32_t WFNN_VERSION = 1U;
inline constexpr uint32_t INPUT_SIZE = 768U;
inline constexpr uint32_t HIDDEN_SIZE = 256U;
inline constexpr uint32_t QA = 255U;
inline constexpr uint32_t QB = 64U;
inline constexpr uint32_t SCALE = 400U;
inline constexpr uint32_t FLAG_TRAINED = 1U;

#pragma pack(push, 1)
struct FileHeader {
    uint32_t magic;
    uint32_t version;
    uint32_t input_size;
    uint32_t hidden_size;
    uint32_t qa;
    uint32_t qb;
    uint32_t scale;
    uint32_t flags;
    uint64_t payload_fnv1a;
    char description[64];
};
#pragma pack(pop)

static_assert(sizeof(FileHeader) == 104, "WFNN FileHeader must be exactly 104 bytes");

inline constexpr size_t PAYLOAD_BYTES =
    (INPUT_SIZE * HIDDEN_SIZE * sizeof(int16_t)) +  // ft_weight
    (HIDDEN_SIZE * sizeof(int16_t)) +               // ft_bias
    (2 * HIDDEN_SIZE * sizeof(int16_t)) +           // out_weight
    sizeof(int32_t);                                // out_bias

inline constexpr size_t TOTAL_FILE_BYTES = sizeof(FileHeader) + PAYLOAD_BYTES;

inline int feature_index(Color perspective, Piece p, Square sq) {
    int rel_color = (piece_color(p) == perspective) ? 0 : 1;
    int rel_sq = (perspective == WHITE) ? static_cast<int>(sq)
                                        : static_cast<int>(flip_rank(sq));
    return rel_color * 384 + static_cast<int>(piece_type(p)) * 64 + rel_sq;
}

uint64_t fnv1a_64(const uint8_t* data, size_t len);

struct alignas(32) Accumulator {
    std::array<int16_t, HIDDEN_SIZE> values[COLOR_NB]{};
};

class Network {
public:
    Network() = default;

    // Loads and strictly validates a WFNN v1 binary file from disk.
    bool load_from_file(const std::string& path, std::string* error = nullptr);

    // Loads and strictly validates a WFNN v1 binary buffer from memory (used by WASM / tests).
    bool load_from_memory(const uint8_t* data, size_t size, std::string* error = nullptr);

    bool is_loaded() const { return loaded_; }
    bool is_trained() const { return (flags_ & FLAG_TRAINED) != 0; }
    const std::string& description() const { return description_; }
    const std::string& source_path() const { return source_path_; }

    // Full accumulator refresh from scratch for both perspectives.
    void refresh(const Position& pos, Accumulator& acc) const;

    // Incremental single-piece updates.
    void add_feature(Accumulator& acc, Piece p, Square sq) const;
    void remove_feature(Accumulator& acc, Piece p, Square sq) const;

    // Evaluates position from side-to-move perspective in centipawns.
    // Uses AVX2/SSE4.1 when compiled with support, otherwise portable scalar fallback.
    Score evaluate(const Accumulator& acc, Color stm) const;
    Score evaluate_fresh(const Position& pos) const;

    // Returns exact SIMD backend string compiled into this binary.
    static const char* simd_backend();

    // Writes current weights to WFNN v1 buffer (used for tests / tools).
    std::vector<uint8_t> serialize() const;

    // Initializes a small deterministic (untrained!) structural network for tests.
    // Explicitly marks flags_ = 0 (NOT trained).
    void init_untrained_test_network();

private:
    bool loaded_ = false;
    uint32_t flags_ = 0;
    std::string description_;
    std::string source_path_;

    alignas(32) std::array<int16_t, INPUT_SIZE * HIDDEN_SIZE> ft_weight_{};
    alignas(32) std::array<int16_t, HIDDEN_SIZE> ft_bias_{};
    alignas(32) std::array<int16_t, 2 * HIDDEN_SIZE> out_weight_{};
    int32_t out_bias_ = 0;
    bool fast_madd_safe_ = false;
};

// Incremental accumulator stack bound to a Position via EvalObserver.
class AccumulatorStack : public EvalObserver {
public:
    explicit AccumulatorStack(const Network* net = nullptr);

    void set_network(const Network* net) { net_ = net; }
    const Network* network() const { return net_; }

    void sync(const Position& pos);
    const Accumulator& current() const { return stack_[top_]; }

    void on_refresh(const Position& pos) override;
    void on_piece_add(Piece p, Square sq) override;
    void on_piece_remove(Piece p, Square sq) override;
    void on_push_state() override;
    void on_pop_state() override;

    bool is_valid() const { return valid_; }

private:
    const Network* net_ = nullptr;
    std::vector<Accumulator> stack_;
    int top_ = 0;
    bool valid_ = false;
};

}  // namespace waterfish::nnue
