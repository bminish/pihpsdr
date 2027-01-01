/* Copyright (C)
* 2026 - Brendan Minish, EI6IZ
*
*   This program is free software: you can redistribute it and/or modify
*   it under the terms of the GNU General Public License as published by
*   the Free Software Foundation, either version 3 of the License, or
*   (at your option) any later version.
*
*   This program is distributed in the hope that it will be useful,
*   but WITHOUT ANY WARRANTY; without even the implied warranty of
*   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
*   GNU General Public License for more details.
*
*   You should have received a copy of the GNU General Public License
*   along with this program.  If not, see <https://www.gnu.org/licenses/>.
*
*/

#ifndef _RADE_PAIR_H_
#define _RADE_PAIR_H_

//
// The front end of librade's two-receiver RADE V2 decoder (rade_rx_diversity()): two coherent signals in, both at 8 kHz out, treated
// exactly alike: shifted (raw samples only), decimated, limited to the V2 band and set to one level together. That
// keeps the level between the antennas as it came in, which is for the receivers' AGCs or the operator (Balance ATT, Link AGC)
// to get right; the decoder is trained for antennas within a few dB of each other.
//
// It knows nothing of librade or the rest of piHPSDR, so tools/rade/score uses the very same code.
//
#define RADE_PAIR_FS          8000
#define RADE_PAIR_TAU_LINKED  0.5        // s: the average that sets the level

typedef enum {
  RADE_PAIR_LINKED = 0,      // one gain for both, as in piHPSDR
  RADE_PAIR_EQUAL = 1        // offline, on raw recordings: a gain each, as two slow AGCs would do
} rade_pair_level_t;

typedef struct { float re, im; } rade_pair_c;

typedef struct rade_pair rade_pair_t;

// rate: a multiple of 8000. NULL if it is not, or out of memory.
rade_pair_t *rade_pair_open(int rate, rade_pair_level_t level, double tau_s);
void rade_pair_close(rade_pair_t *p);

//
// n samples (interleaved I, Q) of each antenna in; b NULL: only one antenna, given to both outputs.
// offset: the receiver's CTUN/RIT offset in Hz (vfo.offset). conj: the wanted signal is above the dial (USB: the
// raw samples are inverted against RF). out_a, out_b: room for n / (rate / 8000) + 1. Returns the samples written to each.
//
int rade_pair_process(rade_pair_t *p, const double *a, const double *b, int n, double offset, int conj,
                      rade_pair_c *out_a, rade_pair_c *out_b);

// Level of each antenna as it came in, in the V2 band, dB re 1.0 over the averaging time: for the log.
void rade_pair_levels(const rade_pair_t *p, float db[2]);

#endif
