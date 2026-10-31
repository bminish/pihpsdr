#
# Checks of our own changes to WDSP against the built wdsp/libwdsp.a.
#
#   make -C test/wdsp run
#
TOP    = ../..
CFLAGS = -O2 -Wall -I$(TOP)/wdsp
LIBS   = $(TOP)/wdsp/libwdsp.a `pkg-config --libs fftw3 fftw3f` -lpthread -lm

all: test_eq_zero test_lms_start

test_eq_zero: test_eq_zero.c $(TOP)/wdsp/libwdsp.a
	$(CC) $(CFLAGS) -o $@ $< $(LIBS)

test_lms_start: test_lms_start.c $(TOP)/wdsp/libwdsp.a
	$(CC) $(CFLAGS) -o $@ $< $(LIBS)

run: test_eq_zero test_lms_start
	./test_eq_zero
	./test_lms_start

clean:
	rm -f test_eq_zero test_lms_start

.PHONY: all run clean
