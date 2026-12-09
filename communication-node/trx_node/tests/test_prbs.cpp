// Native tests for prbs.h (story #9). Run from this directory:
//   g++ -std=c++11 -Wall -I.. test_prbs.cpp -o test_prbs && ./test_prbs
#include <cstdio>
#include <cstdint>
#include <cstring>

#include "prbs.h"

static int failures = 0;

#define CHECK(cond, msg)                          \
    do {                                          \
        if (!(cond)) {                            \
            printf("FAIL: %s\n", msg);            \
            failures++;                           \
        }                                         \
    } while (0)

static void test_prbs_stream_matches_the_hand_derived_prefix() {
    // first 16 bits of seed 0x0001 with the 16-bit maximal Galois LFSR
    // (mask 0xB400), derived by hand from the shift rule
    static const uint8_t EXPECTED[16] = {1, 0, 0, 0, 0, 0, 0, 0,
                                         0, 0, 0, 1, 0, 1, 1, 0};
    uint16_t state = 0x0001;
    for (int i = 0; i < 16; i++) {
        CHECK(prbs_next_bit(&state) == EXPECTED[i],
              "prbs stream diverges from the hand-derived prefix");
    }
}

static void test_prbs_period_is_65535() {
    // maximal-length 16-bit LFSR: after 65535 emitted bits the state
    // is back at the seed and the stream repeats
    uint16_t state = 0x0001;
    for (uint32_t i = 0; i < 65535; i++) {
        (void)prbs_next_bit(&state);
    }
    CHECK(state == 0x0001, "the prbs state must return to the seed");
}

static void test_prbs_fill_matches_the_stream_and_keeps_caller_state() {
    // prbs_fill must produce exactly the first N bytes of the stream
    // (MSB-first) and must NOT advance the caller's state
    uint16_t stream_state = 0xACE1;
    uint8_t expected[8];
    for (int i = 0; i < 8; i++) {
        uint8_t byte = 0;
        for (int b = 0; b < 8; b++) {
            byte = (uint8_t)((byte << 1) | prbs_next_bit(&stream_state));
        }
        expected[i] = byte;
    }

    uint16_t caller_state = 0xACE1;
    uint8_t filled[8];
    prbs_fill(caller_state, filled, 8);
    CHECK(memcmp(expected, filled, 8) == 0, "fill must match the stream");
    CHECK(caller_state == 0xACE1, "fill must not mutate the caller's state");
}

static void test_prbs_block_state_matches_stream_positions() {
    // invariante del diseno auto-localizado (story #9): los bits del
    // bloque i son siempre stream[i*176..+176) desde la semilla
    uint16_t seed = 0xACE1;

    uint16_t state = seed;
    uint8_t block1[22];
    prbs_fill(prbs_block_state(seed, 1, 176), block1, 22);
    uint8_t manual[22];
    for (int i = 0; i < 176; i++) {
        (void)prbs_next_bit(&state);
    }
    for (int i = 0; i < 176; i++) {
        uint8_t bit = prbs_next_bit(&state);
        manual[i / 8] = (uint8_t)((manual[i / 8] << 1) | bit);
    }
    CHECK(memcmp(block1, manual, 22) == 0,
          "block 1 must be stream[176..352)");

    // el bloque 255 vive al final de la porcion cubierta por el indice,
    // y no coincide con el bloque 0
    uint8_t block255[22];
    prbs_fill(prbs_block_state(seed, 255, 176), block255, 22);
    uint8_t block0[22];
    prbs_fill(seed, block0, 22);
    CHECK(memcmp(block255, block0, 22) != 0,
          "block 255 and block 0 must be different stream positions");
}

static void test_prbs_is_deterministic_per_seed() {
    uint16_t a = 0xACE1;
    uint16_t b = 0xACE1;
    for (int i = 0; i < 1000; i++) {
        CHECK(prbs_next_bit(&a) == prbs_next_bit(&b),
              "the same seed must produce the same stream");
    }
}

static void test_distinct_seeds_produce_distinct_streams() {
    // la semilla es configurable (1..65535): dos semillas distintas no
    // pueden producir el mismo stream
    uint16_t a = 0x0001;
    uint16_t b = 0x0003;
    int differing_bits = 0;
    for (int i = 0; i < 100; i++) {
        if (prbs_next_bit(&a) != prbs_next_bit(&b)) {
            differing_bits++;
        }
    }
    CHECK(differing_bits > 0, "distinct seeds must produce distinct streams");
}

int main() {
    test_prbs_stream_matches_the_hand_derived_prefix();
    test_prbs_period_is_65535();
    test_prbs_fill_matches_the_stream_and_keeps_caller_state();
    test_prbs_block_state_matches_stream_positions();
    test_prbs_is_deterministic_per_seed();
    test_distinct_seeds_produce_distinct_streams();

    if (failures == 0) {
        printf("all prbs tests passed\n");
        return 0;
    }
    printf("%d prbs test(s) failed\n", failures);
    return 1;
}
