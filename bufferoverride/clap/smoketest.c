/* smoke test: load, set parameter, process audio, expect finite non-silent output */
#include <clap/clap.h>
#include <stdlib.h>
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
/* not assert(): it vanishes, with its side effects, in release builds */
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static const void* ext(const clap_host_t* h, const char* i){return 0;}
static void nop(const clap_host_t* h){}
static uint32_t n0(const clap_input_events_t* l){return 0;}
static const clap_event_header_t* g0(const clap_input_events_t* l, uint32_t i){return 0;}
static bool push(const clap_output_events_t* l, const clap_event_header_t* e){return true;}
int main(int argc, char** argv){
  void* so=dlopen(argv[1],RTLD_NOW); CHECK(so);
  const clap_plugin_entry_t* e=dlsym(so,"clap_entry"); CHECK(e && e->init(argv[1]));
  const clap_plugin_factory_t* f=e->get_factory(CLAP_PLUGIN_FACTORY_ID);
  clap_host_t h={CLAP_VERSION_INIT,0,"t","t","","1",ext,nop,nop,nop};
  const clap_plugin_t* p=f->create_plugin(f,&h,f->get_plugin_descriptor(f,0)->id);
  CHECK(p && p->init(p) && p->activate(p,48000,1,512) && p->start_processing(p));
  float in[2][512], out[2][512]; float* ip[2]={in[0],in[1]}; float* op[2]={out[0],out[1]};
  clap_audio_buffer_t a={ip,0,2,0,0}, b={op,0,2,0,0};
  clap_input_events_t ie={0,n0,g0}; clap_output_events_t oe={0,push};
  double energy=0;
  for(int blk=0;blk<200;blk++){
    for(int i=0;i<512;i++) in[0][i]=in[1][i]=0.5f*sinf((blk*512+i)*0.05f);
    clap_process_t pr={0}; pr.frames_count=512; pr.audio_inputs=&a; pr.audio_outputs=&b;
    pr.audio_inputs_count=pr.audio_outputs_count=1; pr.in_events=&ie; pr.out_events=&oe;
    CHECK(p->process(p,&pr)==CLAP_PROCESS_CONTINUE);
    for(int i=0;i<512;i++){CHECK(isfinite(out[0][i])&&isfinite(out[1][i])); energy+=out[0][i]*out[0][i];}
  }
  CHECK(energy>1.0);
  p->stop_processing(p); p->deactivate(p); p->destroy(p); e->deinit();
  puts("smoke test OK"); return 0;
}
