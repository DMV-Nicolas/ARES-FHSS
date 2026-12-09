// fec.h - FEC math for the FHSS link (story #8): Hamming(7,4) + CRC-8.
// Pure C/C++ with no Arduino dependencies, so the native tests
// (tests/test_fec.cpp) and the firmware share the exact implementation.

#ifndef TRX_NODE_FEC_H
#define TRX_NODE_FEC_H

#include <stdint.h>

// Standard even-parity Hamming(7,4): codeword positions 1..7 carry
// c1=p1, c2=p2, c3=d1, c4=p3, c5=d2, c6=d3, c7=d4, with p1 = c3^c5^c7,
// p2 = c3^c6^c7 and p3 = c5^c6^c7. Index = data nibble, value = the
// 7-bit codeword (MSB = c1).
static const uint8_t HAMMING_CODEWORDS[16] = {
    0b0000000, 0b1101001, 0b0101010, 0b1000011,
    0b1001100, 0b0100101, 0b1100110, 0b0001111,
    0b1110000, 0b0011001, 0b1011010, 0b0110011,
    0b0111100, 0b1010101, 0b0010110, 0b1111111,
};

uint8_t hamming_encode_nibble(uint8_t data) {
    return HAMMING_CODEWORDS[data & 0x0F];
}

typedef struct {
    uint8_t data;       // decoded 4 data bits
    uint8_t corrected;  // 1 if a single-bit error was fixed
} hamming_result_t;

hamming_result_t hamming_decode_nibble(uint8_t code) {
    // bits of the 7-bit codeword, MSB = c1
    uint8_t c1 = (code >> 6) & 1;
    uint8_t c2 = (code >> 5) & 1;
    uint8_t c3 = (code >> 4) & 1;
    uint8_t c4 = (code >> 3) & 1;
    uint8_t c5 = (code >> 2) & 1;
    uint8_t c6 = (code >> 1) & 1;
    uint8_t c7 = code & 1;

    // syndrome: s3 s2 s1 (binary) is the 1-based position of the bad bit
    uint8_t s1 = c1 ^ c3 ^ c5 ^ c7;
    uint8_t s2 = c2 ^ c3 ^ c6 ^ c7;
    uint8_t s3 = c4 ^ c5 ^ c6 ^ c7;
    uint8_t pos = s1 | (s2 << 1) | (s3 << 2);

    hamming_result_t result;
    result.corrected = pos != 0 ? 1 : 0;
    if (result.corrected) {
        // flip the offending bit (positions map 1..7 to c1..c7)
        code ^= (uint8_t)(1 << (7 - pos));
        c3 = (code >> 4) & 1;
        c5 = (code >> 2) & 1;
        c6 = (code >> 1) & 1;
        c7 = code & 1;
    }
    result.data = (uint8_t)((c3 << 3) | (c5 << 2) | (c6 << 1) | c7);
    return result;
}

// CRC-8 poly 0x07, init 0x00, no reflection (CRC-8/SMBUS).
uint8_t crc8(const uint8_t* data, int len) {
    uint8_t crc = 0;
    for (int i = 0; i < len; i++) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; bit++) {
            crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07) : (uint8_t)(crc << 1);
        }
    }
    return crc;
}

// Block FEC: each byte becomes two nibbles (high first); each nibble
// becomes a 7-bit codeword packed MSB-first into the output bit stream.
// The 'M' payload block (story #8) is fixed: 1 length byte + 11 text
// bytes -> 24 codewords x 7 bits = 168 bits = exactly 21 bytes.
#define FEC_IN_BYTES 12
#define FEC_OUT_BYTES 21

void fec_encode(const uint8_t* in, int in_len, uint8_t* out) {
    int bits_pending = 0;
    uint8_t accumulator = 0;
    int out_pos = 0;
    for (int i = 0; i < in_len; i++) {
        uint8_t nibbles[2] = {(uint8_t)(in[i] >> 4), (uint8_t)(in[i] & 0x0F)};
        for (int n = 0; n < 2; n++) {
            uint8_t code = hamming_encode_nibble(nibbles[n]);
            for (int b = 6; b >= 0; b--) {
                accumulator = (uint8_t)((accumulator << 1) | ((code >> b) & 1));
                if (++bits_pending == 8) {
                    out[out_pos++] = accumulator;
                    bits_pending = 0;
                    accumulator = 0;
                }
            }
        }
    }
    if (bits_pending > 0) {
        out[out_pos] = (uint8_t)(accumulator << (8 - bits_pending));
    }
}

// Inverse of fec_encode. Writes decoded bytes to out (at least
// in_len*4/7) and counts fixed bits in corrected_bits. Returns the
// number of decoded data bytes, or -1 if in_len is not a whole block.
int fec_decode(const uint8_t* in, int in_len, uint8_t* out, uint32_t* corrected_bits) {
    if (in_len % 7 != 0) {
        return -1;  // 7-bit codewords cannot split these bytes
    }
    int total_bits = in_len * 8;
    int codewords = total_bits / 7;
    int out_pos = 0;
    uint8_t nibble = 0;
    int nibble_bits = 0;
    uint32_t fixed = 0;

    for (int cw = 0; cw < codewords; cw++) {
        uint8_t code = 0;
        for (int b = 0; b < 7; b++) {
            int index = cw * 7 + b;
            code = (uint8_t)((code << 1) | ((in[index / 8] >> (7 - index % 8)) & 1));
        }
        hamming_result_t r = hamming_decode_nibble(code);
        fixed += r.corrected;
        nibble = (uint8_t)((nibble << 4) | r.data);
        if (++nibble_bits == 2) {
            out[out_pos++] = nibble;
            nibble_bits = 0;
        }
    }
    if (corrected_bits != 0) {
        *corrected_bits = fixed;
    }
    return out_pos;
}

#endif  // TRX_NODE_FEC_H
