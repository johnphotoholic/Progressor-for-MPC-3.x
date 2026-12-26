/* A stand-in for libasound: hands every note to the test. */
#include <stdlib.h>
#include <string.h>
struct ev { unsigned char type, flags, tag, queue; unsigned time[2]; unsigned char sc, sp, dc, dp, ch, note, vel, off; unsigned dur, pad; };
__attribute__((visibility("default"))) void (*fake_hook)(int client, const struct ev*) = 0;
__attribute__((visibility("default"))) char fake_names[16][32]; static int clients; struct seq { int id, ports; };
#define X __attribute__((visibility("default")))
X int snd_seq_open(void** s, const char* n, int a, int b) { struct seq* q = calloc(1, sizeof *q); q->id = clients++; *s = q; return 0; }
X int snd_seq_close(void* s) { free(s); return 0; }
X int snd_seq_set_client_name(void* s, const char* n) { strncpy(fake_names[((struct seq*)s)->id % 16], n, 31); return 0; }
X int snd_seq_create_simple_port(void* s, const char* n, unsigned a, unsigned b) { return ((struct seq*)s)->ports++; }
X int snd_seq_event_output_direct(void* s, struct ev* e) { if (fake_hook) fake_hook(((struct seq*)s)->id, e); return 28; }
X int snd_seq_port_info_malloc(void** p) { *p = calloc(1, 8); return 0; }
X void snd_seq_port_info_free(void* p) { free(p); }
X int snd_seq_get_port_info(void* s, int port, void* i) { *(int*)i = port == 0; return 0; }
X int snd_seq_port_info_get_read_use(const void* i) { return *(const int*)i; }
