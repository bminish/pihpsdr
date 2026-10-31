/*
 * One sample pair at a time into the engine.
 *
 * Upstream's f9fd28d8 made diversity_auto_sample() take a whole receive
 * buffer (interleaved I/Q, one array per ADC) instead of one pair. The
 * tests make their signals pair by pair and pace themselves by the pair,
 * so they go through this. The engine fills its own block sample by
 * sample either way, so the buffer length changes nothing it computes.
 */
#ifndef FEED_H
#define FEED_H

#include "diversity_auto.h"

static inline void feed_pair(double i0, double q0, double i1, double q1) {
  double c0[2] = { i0, q0 };
  double c1[2] = { i1, q1 };
  diversity_auto_sample(c0, c1, 1);
}

#endif
