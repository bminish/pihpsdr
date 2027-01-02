// WDSP's own AGC for agc_compare.c, which cannot have WDSP's headers beside opus's. wcpAGC.c is included to get at the linked pair, which is static.
// Settings as RXA.c creates it, with those of rx_set_agc() (receiver.c) on top.
#include "wcpAGC.c"
WCPAGC mk(double*x,int bs,double top,double dec,double hang){return create_wcpagc(1,5,1,x,x,bs,48000,0.002,dec/1000,4,pow(10,top/20),pow(10,35/200.0),1000,1,1,.25,.005,5,1,.5,hang/1000,0.0,.1);}
double volts(WCPAGC g){return g->volts;} int atmax(WCPAGC g){return g->volts<=g->min_volts*1.0001;} void pairx(WCPAGC a,WCPAGC b){xwcpagc_pair(a,b);}
