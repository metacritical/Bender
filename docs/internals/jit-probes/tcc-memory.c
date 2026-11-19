/* AI-authored libtcc API probe: exact emitted unit or small language feature. */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "libtcc.h"
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec*1000.0+t.tv_nsec/1e6; }
int main(int argc,char **argv) {
    FILE *f=fopen(argv[1],"rb"); if (!f) return 2;
    fseek(f,0,SEEK_END); long n=ftell(f); rewind(f);
    char *c=calloc(n+1,1); fread(c,1,n,f); fclose(f);
    TCCState *s=tcc_new(); tcc_set_lib_path(s,argv[2]);
    tcc_set_options(s,"-nostdlib -Wl,-nostdlib");
    tcc_add_include_path(s,"build"); tcc_add_include_path(s,"src/include");
    tcc_add_sysinclude_path(s,argv[3]);
    tcc_set_output_type(s,TCC_OUTPUT_MEMORY);
    double start=now(); int r=tcc_compile_string(s,c);
    printf("compile_status=%d compile_ms=%.3f\n",r,now()-start);
    if (!r) { start=now(); r=tcc_relocate(s); printf("relocate_status=%d relocate_ms=%.3f\n",r,now()-start); }
    tcc_delete(s); free(c); return r ? 1:0;
}
