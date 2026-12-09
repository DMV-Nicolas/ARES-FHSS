// Native tests for fec.h (story #8). Run from this directory:
//   g++ -std=c++11 -Wall -I.. test_fec.cpp -o test_fec && ./test_fec
#include <cstdio>
#include <cstdint>
#include <cstring>

#include "fec.h"

static int failures = 0;

#define CHECK(cond, msg)                          \
    do {                                          \
        if (!(cond)) {                            \
            printf("FAIL: %s\n", msg);            \
            failures++;                           \
        }                                         \
    } while (0)

// Reference codewords DERIVED IN THE TEST from the standard definition
// (c1=p1, c2=p2, c3=d1, c4=p3, c5=d2, c6=d3, c7=d4, with p1=d1^d2^d4,
// p2=d1^d3^d4, p3=d2^d3^d4): independent of the table in fec.h.
static uint8_t reference_codeword(uint8_t d) {
    uint8_t d1 = (d >> 3) & 1;
    uint8_t d2 = (d >> 2) & 1;
    uint8_t d3 = (d >> 1) & 1;
    uint8_t d4 = d & 1;
    uint8_t p1 = d1 ^ d2 ^ d4;
    uint8_t p2 = d1 ^ d3 ^ d4;
    uint8_t p3 = d2 ^ d3 ^ d4;
    return (uint8_t)((p1 << 6) | (p2 << 5) | (d1 << 4) | (p3 << 3) |
                     (d2 << 2) | (d3 << 1) | d4);
}

static void test_hamming_encode_matches_the_standard_table() {
    for (int data = 0; data < 16; data++) {
        CHECK(hamming_encode_nibble((uint8_t)data) == reference_codeword((uint8_t)data),
              "encode(nibble) diverges from the standard definition");
    }
}

static void test_hamming_decode_clean_codeword_returns_data() {
    for (int data = 0; data < 16; data++) {
        hamming_result_t r = hamming_decode_nibble(hamming_encode_nibble((uint8_t)data));
        CHECK(r.data == data, "clean decode must return the original nibble");
        CHECK(r.corrected == 0, "a clean codeword must not report corrections");
    }
}

static void test_hamming_decode_corrects_a_single_bit_error() {
    // SEC property: any single flipped bit of any codeword is recovered
    for (int data = 0; data < 16; data++) {
        for (int bit = 0; bit < 7; bit++) {
            uint8_t code = (uint8_t)(hamming_encode_nibble((uint8_t)data) ^ (1 << bit));
            hamming_result_t r = hamming_decode_nibble(code);
            CHECK(r.data == data, "a single-bit error must be corrected");
            CHECK(r.corrected == 1, "a corrected codeword must report exactly one fix");
        }
    }
}

static void test_crc8_matches_the_reference_vector() {
    // CRC-8 poly 0x07, init 0x00: the standard check value
    CHECK(crc8((const uint8_t*)"123456789", 9) == 0xF4,
          "crc8 must match the CRC-8/SMBUS check value");
}

static void test_block_roundtrip_preserves_12_bytes() {
    // known pattern covering both nibble kinds and bit edges
    uint8_t in[12] = {0x00, 0x01, 0x0F, 0x10, 0x55, 0xAA,
                      0x80, 0xFF, 0x7E, 0xC3, 0x99, 0x66};
    uint8_t out[FEC_OUT_BYTES];
    uint8_t back[12];
    uint32_t corrected = 99;

    fec_encode(in, 12, out);
    fec_decode(out, FEC_OUT_BYTES, back, &corrected);

    CHECK(memcmp(in, back, 12) == 0, "block roundtrip must preserve the data");
    CHECK(corrected == 0, "a clean block must not report corrections");
}

static void test_block_single_bit_flip_is_corrected() {
    uint8_t in[12] = {0x00, 0x01, 0x0F, 0x10, 0x55, 0xAA,
                      0x80, 0xFF, 0x7E, 0xC3, 0x99, 0x66};
    uint8_t out[FEC_OUT_BYTES];
    fec_encode(in, 12, out);

    // every single flipped bit of the encoded block must be recovered
    for (int pos = 0; pos < FEC_OUT_BYTES * 8; pos++) {
        uint8_t corrupted[FEC_OUT_BYTES];
        memcpy(corrupted, out, FEC_OUT_BYTES);
        corrupted[pos / 8] ^= (uint8_t)(1 << (7 - pos % 8));

        uint8_t back[12];
        uint32_t corrected = 0;
        fec_decode(corrupted, FEC_OUT_BYTES, back, &corrected);
        CHECK(memcmp(in, back, 12) == 0, "single-bit flip must be corrected");
        CHECK(corrected == 1, "exactly one bit must be reported as fixed");
    }
}

static void test_fec_decode_rejects_a_length_that_cannot_split_in_codewords() {
    uint8_t out[12];
    uint32_t corrected = 0;
    uint8_t in[3] = {0};

    CHECK(fec_decode(in, 3, out, &corrected) == -1,
          "a length that is not a multiple of 7 must be rejected");
}

static void test_block_of_all_zeros_roundtrips() {
    // caso degenerado: todos los codewords con sindrome 0
    uint8_t in[12] = {0};
    uint8_t out[FEC_OUT_BYTES];
    uint8_t back[12];
    uint32_t corrected = 99;

    fec_encode(in, 12, out);
    fec_decode(out, FEC_OUT_BYTES, back, &corrected);

    CHECK(memcmp(in, back, 12) == 0, "the all-zero block must roundtrip");
    CHECK(corrected == 0, "the all-zero block must not report corrections");
}

// The 'M' v2 acceptance pipeline of deliver_message (firmware-only
// logic so far): CRC of the received block first, correction if it
// fails, then re-encode and CRC re-check of the corrected block.
static bool accept_frame(const uint8_t* encoded, uint8_t crc_byte, uint32_t* fixed_out) {
    uint8_t decoded[FEC_IN_BYTES];
    uint32_t fixed = 0;
    if (fec_decode(encoded, FEC_OUT_BYTES, decoded, &fixed) < 0) {
        return false;
    }
    bool crc_ok = crc8(encoded, FEC_OUT_BYTES) == crc_byte;
    if (!crc_ok) {
        uint8_t reencoded[FEC_OUT_BYTES];
        fec_encode(decoded, FEC_IN_BYTES, reencoded);
        if (crc8(reencoded, FEC_OUT_BYTES) != crc_byte) {
            return false;
        }
    }
    *fixed_out = fixed;
    return true;
}

static void build_frame(uint8_t* encoded, uint8_t* crc_byte) {
    // payload: length byte + text, like the firmware's 'M' frames
    uint8_t payload[FEC_IN_BYTES] = {5, 'h', 'o', 'l', 'a', '!'};
    fec_encode(payload, FEC_IN_BYTES, encoded);
    *crc_byte = crc8(encoded, FEC_OUT_BYTES);
}

static void test_acceptance_pipeline_accepts_a_clean_frame() {
    uint8_t encoded[FEC_OUT_BYTES];
    uint8_t crc_byte;
    build_frame(encoded, &crc_byte);

    uint32_t fixed = 99;
    CHECK(accept_frame(encoded, crc_byte, &fixed),
          "a clean frame must be accepted");
    CHECK(fixed == 0, "a clean frame must report no corrections");
}

static void test_acceptance_pipeline_recovers_a_single_bit_error() {
    uint8_t encoded[FEC_OUT_BYTES];
    uint8_t crc_byte;
    build_frame(encoded, &crc_byte);

    uint8_t corrupted[FEC_OUT_BYTES];
    memcpy(corrupted, encoded, FEC_OUT_BYTES);
    corrupted[10] ^= 0x04;  // un bit del payload codificado

    uint32_t fixed = 0;
    CHECK(accept_frame(corrupted, crc_byte, &fixed),
          "a single-bit error must be corrected and accepted");
    CHECK(fixed == 1, "exactly one bit must be reported as fixed");
}

static void test_acceptance_pipeline_rejects_a_double_error_in_one_codeword() {
    uint8_t encoded[FEC_OUT_BYTES];
    uint8_t crc_byte;
    build_frame(encoded, &crc_byte);

    uint8_t corrupted[FEC_OUT_BYTES];
    memcpy(corrupted, encoded, FEC_OUT_BYTES);
    corrupted[5] ^= 0x0C;  // dos bits del mismo codeword (bits 42 y 43): miscorrige

    uint32_t fixed = 0;
    CHECK(!accept_frame(corrupted, crc_byte, &fixed),
          "a miscorrection must be caught by the CRC re-check");
}

static void test_acceptance_pipeline_rejects_a_corrupted_crc_byte() {
    uint8_t encoded[FEC_OUT_BYTES];
    uint8_t crc_byte;
    build_frame(encoded, &crc_byte);

    uint32_t fixed = 0;
    CHECK(!accept_frame(encoded, (uint8_t)(crc_byte ^ 0x10), &fixed),
          "a corrupted CRC byte must reject the frame even with a perfect body");
}

int main() {
    test_hamming_encode_matches_the_standard_table();
    test_hamming_decode_clean_codeword_returns_data();
    test_hamming_decode_corrects_a_single_bit_error();
    test_crc8_matches_the_reference_vector();
    test_block_roundtrip_preserves_12_bytes();
    test_block_single_bit_flip_is_corrected();
    test_fec_decode_rejects_a_length_that_cannot_split_in_codewords();
    test_block_of_all_zeros_roundtrips();
    test_acceptance_pipeline_accepts_a_clean_frame();
    test_acceptance_pipeline_recovers_a_single_bit_error();
    test_acceptance_pipeline_rejects_a_double_error_in_one_codeword();
    test_acceptance_pipeline_rejects_a_corrupted_crc_byte();

    if (failures == 0) {
        printf("all fec tests passed\n");
        return 0;
    }
    printf("%d fec test(s) failed\n", failures);
    return 1;
}
