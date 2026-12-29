#
# test_agcpair:    the binaural paired AGC against the built WDSP
#                  (wdsp/libwdsp.a).
# test_split_path: the sample path of the ear split, cut out of
#                  src/receiver.c so it cannot drift from the radio's.
#
#   make -C test/binaural run
#
TOP    = ../..
CFLAGS = -O2 -Wall -I$(TOP)/wdsp
LIBS   = $(TOP)/wdsp/libwdsp.a `pkg-config --libs fftw3 fftw3f` -lpthread -lm

all: test_agcpair test_split_path

test_agcpair: test_agcpair.c $(TOP)/wdsp/libwdsp.a
	$(CC) $(CFLAGS) -o $@ $< $(LIBS)

split_path.inc: $(TOP)/src/receiver.c
	sed -n '/^void rx_add_iq_samples(/,/^void rx_update_width(/p' $< | sed '$$d' > $@
	@grep -q rx_div_analyse $@ || { echo "the sample path was not found in $<"; rm -f $@; exit 1; }

test_split_path: test_split_path.c split_path.inc
	$(CC) $(CFLAGS) -I$(TOP)/src `pkg-config --cflags gtk+-3.0` -o $@ $< -lm

run: test_agcpair test_split_path
	./test_split_path
	./test_agcpair

clean:
	rm -f test_agcpair test_split_path split_path.inc

.PHONY: all run clean
