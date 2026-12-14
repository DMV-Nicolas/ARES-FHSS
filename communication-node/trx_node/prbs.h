// prbs.h - PRBS bit stream for the benchmark mode (story #9).
// Generator: the same 16-bit maximal-length Galois LFSR the FHSS hop
// table uses (taps 16,14,13,11, mask 0xB400, period 65535), one bit per
// step. Pure C, no Arduino dependencies: the native tests
// (tests/test_prbs.cpp) and the firmware share the implementation.

#ifndef TRX_NODE_PRBS_H
#define TRX_NODE_PRBS_H

#include <stdint.h>

#define PRBS_MASK 0xB400

// Emits the next bit of the stream and advances the state.
uint8_t prbs_next_bit(uint16_t* state) {
    uint8_t bit = (uint8_t)(*state & 1);
    *state = (uint16_t)((*state >> 1) ^ ((*state & 1) ? PRBS_MASK : 0));
    return bit;
}

// Fills a byte buffer with the next bits, MSB-first, starting from a
// COPY of the state (the caller's state is left untouched so the
// receiver can regenerate the same block again if needed).
void prbs_fill(uint16_t state, uint8_t* out, int bytes) {
    for (int i = 0; i < bytes; i++) {
        uint8_t byte = 0;
        for (int b = 0; b < 8; b++) {
            byte = (uint8_t)(byte << 1);
            if (prbs_next_bit(&state)) {
                byte |= 1;
            }
        }
        out[i] = byte;
    }
}

// Stream position of block index i for self-locating PRBS blocks
// (story #9): seed advanced by index*block_bits bits. The index covers
// index_max*block_bits bits, which must stay inside the 65535 period.
uint16_t prbs_block_state(uint16_t seed, uint8_t index, uint16_t block_bits) {
    uint16_t state = seed;
    for (uint32_t i = 0; i < (uint32_t)index * block_bits; i++) {
        (void)prbs_next_bit(&state);
    }
    return state;
}

// Receiver-side decision (story #9, extracted for the native tests):
// which stream position a received block must be compared against.
// Unsynchronized or duplicate or wrap-carrying arrivals regenerate from
// the seed (self-locating); a continuous arrival advances the last
// block's state by delta blocks. delta*block_bits is exact BECAUSE
// rx_state holds the state at the START of rx_block; the index-wrap
// case is deliberately excluded: the stream wraps at bit 65535, not at
// index 255, so crossing the index boundary incrementally would land
// on the wrong stream position.
uint16_t prbs_expected_block_state(uint16_t seed, uint8_t index,
                                   uint16_t block_bits, uint8_t synced,
                                   uint8_t rx_block, uint16_t rx_state) {
    if (!synced || index == 0) {
        return prbs_block_state(seed, index, block_bits);
    }
    uint8_t delta = (uint8_t)(index - rx_block);
    bool continuous = delta >= 1 && delta <= 128 &&
                      (uint16_t)rx_block + delta <= 255;
    if (!continuous) {
        return prbs_block_state(seed, index, block_bits);
    }
    uint16_t state = rx_state;
    for (uint32_t i = 0; i < (uint32_t)delta * block_bits; i++) {
        (void)prbs_next_bit(&state);
    }
    return state;
}

// How many blocks the air ate between the last processed block and this
// one (uint8 subtraction is mod 256, so a wrap from 250 to 5 correctly
// reports 10). index == 0 is a wrap or an emitter reset: never a loss.
uint8_t prbs_lost_blocks(uint8_t rx_block, uint8_t index) {
    uint8_t delta = (uint8_t)(index - rx_block);
    if (delta > 1 && delta <= 128 && index != 0) {
        return delta - 1;
    }
    return 0;
}

#endif  // TRX_NODE_PRBS_H
