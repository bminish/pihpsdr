# Harness for the native RADE work. Needs librade: tools/rade/build_rade.sh
ROOT  := ../..
# RADE_SRC_DIR / RADE_BLD_DIR: as tools/rade/build_rade.sh and the main Makefile take them
RADE_SRC_DIR ?= $(ROOT)/third_party/rade_c-src
RADE_BLD_DIR ?= $(ROOT)/third_party/rade_c-build
RSRC  := $(RADE_SRC_DIR)/src
RBLD  := $(RADE_BLD_DIR)/src
OPUS  := $(RADE_BLD_DIR)/build_opus-prefix/src/build_opus
# Opus first: its dnn/freq.h needs Opus's kiss_fft.h, not rade_c's (see rade_native.mk)
CFLAGS := -O2 -Wall -std=gnu11 -I$(OPUS) -I$(OPUS)/include -I$(OPUS)/celt -I$(OPUS)/dnn -I$(RSRC)
LDFLAGS := -L$(RBLD) -lrade -lm -Wl,-rpath,$(abspath $(RBLD))

all: rade_tx_iq rade_rx_iq rade_decode_iq wdsp_probe test_geometry test_log test_rx_engine test_tx_engine

rade_tx_iq: rade_tx_iq.c
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS)

WDSP := $(ROOT)/wdsp
rade_rx_iq: rade_rx_iq.c $(ROOT)/src/rade_eoo_text.c
	$(CC) $(CFLAGS) -I$(ROOT)/src -o $@ rade_rx_iq.c $(ROOT)/src/rade_eoo_text.c $(LDFLAGS)

rade_decode_iq: rade_decode_iq.c $(ROOT)/src/rade_eoo_text.c
	$(CC) $(CFLAGS) -I$(ROOT)/src -o $@ rade_decode_iq.c $(ROOT)/src/rade_eoo_text.c $(LDFLAGS) \
	  $(OPUS)/.libs/libopus.a

wdsp_probe: wdsp_probe.c $(WDSP)/libwdsp.a
	$(CC) -O2 -Wall -pthread -I$(WDSP) -o $@ $< $(WDSP)/libwdsp.a \
	  `pkg-config --libs fftw3` `pkg-config --libs fftw3f` -lm

test_geometry: test_geometry.c $(ROOT)/src/rade_native.c $(ROOT)/src/rade_pair.c $(ROOT)/src/rade_native_log.c $(ROOT)/src/rade_eoo_text.c $(ROOT)/src/rade_v2_text.c $(ROOT)/src/rade_native.h
	$(CC) $(CFLAGS) -pthread -I$(ROOT)/src -o $@ test_geometry.c $(ROOT)/src/rade_native.c $(ROOT)/src/rade_pair.c $(ROOT)/src/rade_native_log.c $(ROOT)/src/rade_eoo_text.c $(ROOT)/src/rade_v2_text.c \
	  $(LDFLAGS) $(OPUS)/.libs/libopus.a

test_rx_engine: test_rx_engine.c $(ROOT)/src/rade_native.c $(ROOT)/src/rade_pair.c $(ROOT)/src/rade_native_log.c $(ROOT)/src/rade_eoo_text.c $(ROOT)/src/rade_v2_text.c $(ROOT)/src/rade_native.h
	$(CC) $(CFLAGS) -pthread -I$(ROOT)/src -o $@ test_rx_engine.c $(ROOT)/src/rade_native.c $(ROOT)/src/rade_pair.c $(ROOT)/src/rade_native_log.c $(ROOT)/src/rade_eoo_text.c $(ROOT)/src/rade_v2_text.c \
	  $(LDFLAGS) $(OPUS)/.libs/libopus.a

test_tx_live: test_tx_live.c $(ROOT)/src/rade_native.c $(ROOT)/src/rade_pair.c $(ROOT)/src/rade_native_log.c $(ROOT)/src/rade_eoo_text.c $(ROOT)/src/rade_v2_text.c $(ROOT)/src/rade_native.h
	$(CC) $(CFLAGS) -pthread -I$(ROOT)/src -o $@ test_tx_live.c $(ROOT)/src/rade_native.c $(ROOT)/src/rade_pair.c $(ROOT)/src/rade_native_log.c $(ROOT)/src/rade_eoo_text.c $(ROOT)/src/rade_v2_text.c \
	  $(LDFLAGS) $(OPUS)/.libs/libopus.a

test_tx_engine: test_tx_engine.c $(ROOT)/src/rade_native.c $(ROOT)/src/rade_pair.c $(ROOT)/src/rade_native_log.c $(ROOT)/src/rade_eoo_text.c $(ROOT)/src/rade_v2_text.c $(ROOT)/src/rade_native.h
	$(CC) $(CFLAGS) -pthread -I$(ROOT)/src -o $@ test_tx_engine.c $(ROOT)/src/rade_native.c $(ROOT)/src/rade_pair.c $(ROOT)/src/rade_native_log.c $(ROOT)/src/rade_eoo_text.c $(ROOT)/src/rade_v2_text.c \
	  $(LDFLAGS) $(OPUS)/.libs/libopus.a

# interoperability of src/rade_eoo_text.c with freedv-gui's own V1 text code,
# built unmodified from a freedv-gui checkout (FREEDV_SRC = its src/ directory)
FREEDV_SRC ?= $(HOME)/sdr/freedv-gui/build_linux/_deps/freedv_backend-src/src
text_interop/interop: text_interop/interop.cpp $(ROOT)/src/rade_eoo_text.c
	g++ -O1 -std=c++17 -I$(ROOT)/src -I$(FREEDV_SRC) -I$(FREEDV_SRC)/pipeline -I$(RSRC) -I$(OPUS) \
	  -I$(OPUS)/include -I$(OPUS)/celt -I$(OPUS)/dnn -x c++ text_interop/interop.cpp \
	  $(FREEDV_SRC)/pipeline/rade_text.cpp $(FREEDV_SRC)/pipeline/ldpc_encode.cpp \
	  $(FREEDV_SRC)/pipeline/ldpc_decode.cpp -x c $(ROOT)/src/rade_eoo_text.c -o $@

text_interop: text_interop/interop
	./text_interop/interop

# the V2 callsign (src/rade_v2_text.c) against freedv-gui's V2 text code, and through the V2 modem
FREEDV3_SRC ?= $(HOME)/sdr/freedv-gui3/build_linux/_deps/freedv_backend-src/src
v2_text_interop/interop: v2_text_interop/interop.cpp $(ROOT)/src/rade_v2_text.c $(ROOT)/src/rade_v2_text.h
	gcc -O1 -std=gnu11 -I$(ROOT)/src -c $(ROOT)/src/rade_v2_text.c -o v2_text_interop/rade_v2_text.o
	gcc -O1 -I$(FREEDV3_SRC) -c $(FREEDV3_SRC)/util/logging/ulog.c -o v2_text_interop/ulog.o
	g++ -O1 -std=c++17 -I$(ROOT)/src -I$(FREEDV3_SRC) -I$(FREEDV3_SRC)/pipeline -I$(RSRC) -I$(OPUS) -I$(OPUS)/include -I$(OPUS)/celt -I$(OPUS)/dnn \
	  v2_text_interop/interop.cpp $(FREEDV3_SRC)/pipeline/rade_text.cpp v2_text_interop/rade_v2_text.o v2_text_interop/ulog.o \
	  -o $@ $(LDFLAGS) $(OPUS)/.libs/libopus.a -lpthread

v2_text_interop: v2_text_interop/interop test_tx_engine
	./v2_text_interop/interop
	python3 test_v2_text.py

test_tx_level: test_tx_level.c $(ROOT)/src/rade_native.c $(ROOT)/src/rade_pair.c $(ROOT)/src/rade_native_log.c $(ROOT)/src/rade_eoo_text.c $(ROOT)/src/rade_v2_text.c $(ROOT)/src/rade_native.h
	$(CC) $(CFLAGS) -pthread -I$(ROOT)/src -o $@ test_tx_level.c $(ROOT)/src/rade_native.c $(ROOT)/src/rade_pair.c $(ROOT)/src/rade_native_log.c $(ROOT)/src/rade_eoo_text.c $(ROOT)/src/rade_v2_text.c \
	  $(LDFLAGS) $(OPUS)/.libs/libopus.a

test_launch: test_launch.c $(ROOT)/src/rade_launch.c $(ROOT)/src/rade_launch.h
	$(CC) $(CFLAGS) -I$(ROOT)/src -o $@ test_launch.c $(ROOT)/src/rade_launch.c `pkg-config --cflags --libs glib-2.0`

modes_table: modes_table.c $(ROOT)/src/rade_native.c $(ROOT)/src/rade_pair.c $(ROOT)/src/rade_native_log.c $(ROOT)/src/rade_eoo_text.c $(ROOT)/src/rade_v2_text.c $(ROOT)/src/rade_native.h
	$(CC) $(CFLAGS) -pthread -I$(ROOT)/src -o $@ modes_table.c $(ROOT)/src/rade_native.c $(ROOT)/src/rade_pair.c $(ROOT)/src/rade_native_log.c $(ROOT)/src/rade_eoo_text.c $(ROOT)/src/rade_v2_text.c \
	  $(LDFLAGS) $(OPUS)/.libs/libopus.a

test_ctl: test_ctl.c $(ROOT)/src/rade_native_test.c $(ROOT)/src/rade_native_test.h
	$(CC) $(CFLAGS) -pthread -I$(ROOT)/src -o $@ test_ctl.c $(ROOT)/src/rade_native_test.c `pkg-config --cflags --libs glib-2.0` -lm

test_log: test_log.c $(ROOT)/src/rade_native_log.c $(ROOT)/src/rade_native_log.h
	$(CC) $(CFLAGS) -pthread -I$(ROOT)/src -o $@ test_log.c $(ROOT)/src/rade_native_log.c -lm

# what a recorded station sent, decoded and encoded again, for tools/rade/score/rade_paths.py; the same librade
rade_v2_reencode: $(ROOT)/tools/rade/score/rade_v2_reencode.c $(ROOT)/src/rade_pair.c $(ROOT)/src/rade_pair.h
	$(CC) $(CFLAGS) -I$(ROOT)/src -o $@ $< $(ROOT)/src/rade_pair.c $(LDFLAGS)

# every V2 decoder over one two-antenna recording, for tools/rade/score/score_v2.py; needs librade from build_rade_div.sh
rade_v2_compare: $(ROOT)/tools/rade/score/rade_v2_compare.c $(ROOT)/src/rade_pair.c $(ROOT)/src/rade_pair.h $(ROOT)/src/rade_v2_text.c
	$(CC) $(CFLAGS) -I$(ROOT)/src -o $@ $< $(ROOT)/src/rade_pair.c $(ROOT)/src/rade_v2_text.c $(LDFLAGS) $(OPUS)/.libs/libopus.a -ldl

check: test_geometry test_log test_ctl test_tx_live
	./test_geometry
	./test_tx_live
	python3 test_log.py
	python3 test_ctl.py
	python3 test_timing.py

clean:
	rm -f rade_v2_compare v2_text_interop/interop v2_text_interop/*.o modes_table test_launch test_tx_level rade_decode_iq text_interop/interop test_tx_engine test_rx_engine rade_tx_iq rade_rx_iq wdsp_probe test_geometry test_log test_ctl test_tx_live
