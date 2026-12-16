/* Copyright (C)
*  2026 - Brendan Minish, EI6IZ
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

//
// The numbers WDSP's Adaptive Null Estimator uses (wdsp/anull.h), mirrored
// here because anull.h brings in wdsp_platform.h, whose TRUE, FALSE, min
// and max clash with GLib's. No GTK here, so test/diversity/test_anull.c
// can include this beside anull.h and check every value at compile time:
// a WDSP update that renumbers one fails the build rather than mislabel a
// state.
//
#ifndef _WDSP_NULL_IDS_H_
#define _WDSP_NULL_IDS_H_

#define WN_INFO_SIZE        16
#define WN_INFO_STATE        0
#define WN_INFO_COHERENCE    1
#define WN_INFO_DEPTH        2
#define WN_INFO_APPLIED      3
#define WN_INFO_PASSBAND     4
#define WN_INFO_INLIERS      5
#define WN_INFO_DELAY        6
#define WN_INFO_FRAMES       7
#define WN_INFO_DROPPED      8
#define WN_INFO_SYNC         9
#define WN_INFO_MAG         10
#define WN_INFO_PHASE       11
#define WN_INFO_RESTARTS    12
#define WN_INFO_NFFT        13
#define WN_INFO_BINWIDTH    14
#define WN_INFO_LASTSTEP    15

#define WN_STATE_OFF         0
#define WN_STATE_ACQUIRING   1
#define WN_STATE_NULLING     2
#define WN_STATE_LOWCOH      3
#define WN_STATE_HELD        4
#define WN_STATE_UNACQUIRED  5
#define WN_STATE_OBSCURED    6

#define WN_MODE_FLOOR        0
#define WN_MODE_PASSBAND     1
#define WN_MODE_PB_NNR       2

#define WN_CMB_INFO_SIZE     8
#define WN_CMB_STATE         0
#define WN_CMB_SNR_REF       1
#define WN_CMB_SNR_AUX       2
#define WN_CMB_SNR_BASE      3
#define WN_CMB_SNR_CMB       4
#define WN_CMB_GAIN          5
#define WN_CMB_BINS          6

#define WN_CMB_OFF           0
#define WN_CMB_WAITING       1
#define WN_CMB_BASE          2
#define WN_CMB_COMBINING     3

#define WN_SRCH_INFO_SIZE    8
#define WN_SRCH_LOOKS        0
#define WN_SRCH_GROUP        1
#define WN_SRCH_NEEDED       2
#define WN_SRCH_GROUP_COH    3
#define WN_SRCH_BEST_BIN     4
#define WN_SRCH_COHERENT     5
#define WN_SRCH_FREE         6
#define WN_SRCH_PB_BINS      7

//
// WDSP's defaults (ANULL_DEF_* in anull.c, not exported) and the limits
// its setters apply. The menu offers the defaults as "Defaults".
//
#define WN_DEF_GUARD      1500.0
#define WN_DEF_HALF      60000.0
#define WN_DEF_TAU           0.2
#define WN_DEF_MINCOH        0.25
#define WN_MIN_TAU           0.064

#endif
