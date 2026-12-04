/* smoke test: audio, transport, MIDI and state through the CLAP API */
#include <clap/clap.h>
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#define dlopen(path, mode) LoadLibraryA(path)
#define dlsym(library, name) ((void*)GetProcAddress((HMODULE)(library), name))
#else
#include <dlfcn.h>
#endif
#include <math.h>
#include <stdio.h>
#include <string.h>
/* not assert(): it vanishes, with its side effects, in release builds */
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static const void* ext(const clap_host_t* h, const char* i){return 0;}
static void nop(const clap_host_t* h){}
enum { kDivisor = 0, kTempoSync = 3, kMidiMode = 18, kTempoAuto = 20 };  /* from bufferoverride-base.h */
enum { kBlocks = 200, kFrames = 512 };

/* a one-or-two event input list */
static const clap_event_header_t* events[2];
static uint32_t numEvents;
static uint32_t esize(const clap_input_events_t* l){return numEvents;}
static const clap_event_header_t* eget(const clap_input_events_t* l, uint32_t i){return events[i];}
static const clap_input_events_t inEvents={0,esize,eget};
static bool push(const clap_output_events_t* l, const clap_event_header_t* e){return true;}
static const clap_output_events_t outEvents={0,push};

static struct { unsigned char data[1<<16]; size_t size, pos; } blob;
static int64_t bwrite(const clap_ostream_t* s, const void* d, uint64_t n){CHECK(blob.size+n<=sizeof(blob.data)); memcpy(blob.data+blob.size,d,n); blob.size+=n; return n;}
static int64_t bread(const clap_istream_t* s, void* d, uint64_t n){if(n>blob.size-blob.pos)n=blob.size-blob.pos; memcpy(d,blob.data+blob.pos,n); blob.pos+=n; return n;}

static const clap_plugin_factory_t* factory;
static clap_host_t host={CLAP_VERSION_INIT,0,"t","t","","1",ext,nop,nop,nop};

static const clap_plugin_t* create(void){
  const clap_plugin_t* p=factory->create_plugin(factory,&host,factory->get_plugin_descriptor(factory,0)->id);
  CHECK(p && p->init(p) && p->activate(p,48000,1,kFrames) && p->start_processing(p));
  return p;
}
static void destroy(const clap_plugin_t* p){p->stop_processing(p); p->deactivate(p); p->destroy(p);}

static void setParam(const clap_plugin_t* p, clap_id id, double value){
  clap_event_param_value_t e={{sizeof(e),0,CLAP_CORE_EVENT_SPACE_ID,CLAP_EVENT_PARAM_VALUE,0},id,0,-1,-1,-1,-1,value};
  const clap_plugin_params_t* params=p->get_extension(p,CLAP_EXT_PARAMS);
  events[0]=&e.header; numEvents=1; params->flush(p,&inEvents,&outEvents); numEvents=0;
}
static double getParam(const clap_plugin_t* p, clap_id id){
  const clap_plugin_params_t* params=p->get_extension(p,CLAP_EXT_PARAMS);
  double v; CHECK(params->get_value(p,id,&v)); return v;
}

/* process a sine; an optional event goes into the first block, bpm > 0 adds a playing transport */
static void run(const clap_plugin_t* p, const clap_event_header_t* first, double bpm, float* result){
  float in[2][kFrames], out[2][kFrames]; float* ip[2]={in[0],in[1]}; float* op[2]={out[0],out[1]};
  clap_audio_buffer_t a={ip,0,2,0,0}, b={op,0,2,0,0};
  double energy=0;
  for(int blk=0;blk<kBlocks;blk++){
    for(int i=0;i<kFrames;i++) in[0][i]=in[1][i]=0.5f*sinf((blk*kFrames+i)*0.05f);
    clap_event_transport_t t={0};
    t.flags=CLAP_TRANSPORT_HAS_TEMPO|CLAP_TRANSPORT_HAS_BEATS_TIMELINE|CLAP_TRANSPORT_HAS_TIME_SIGNATURE|CLAP_TRANSPORT_IS_PLAYING;
    t.tempo=bpm; t.tsig_num=4; t.tsig_denom=4;
    t.song_pos_beats=(clap_beattime)(blk*kFrames/48000.0*bpm/60.0*CLAP_BEATTIME_FACTOR);
    t.bar_start=t.song_pos_beats/(4*CLAP_BEATTIME_FACTOR)*(4*CLAP_BEATTIME_FACTOR);
    clap_process_t pr={0}; pr.frames_count=kFrames; pr.audio_inputs=&a; pr.audio_outputs=&b;
    pr.audio_inputs_count=pr.audio_outputs_count=1; pr.in_events=&inEvents; pr.out_events=&outEvents;
    pr.transport = bpm>0 ? &t : 0;
    events[0]=first; numEvents=(blk==0 && first)?1:0;
    CHECK(p->process(p,&pr)==CLAP_PROCESS_CONTINUE);
    for(int i=0;i<kFrames;i++){CHECK(isfinite(out[0][i])&&isfinite(out[1][i])); energy+=out[0][i]*out[0][i];}
    if(result) memcpy(result+blk*kFrames,out[0],sizeof(out[0]));
  }
  numEvents=0;
#ifndef SMOKE_NO_ENERGY  /* plugins that only sound with MIDI notes */
  CHECK(energy>1.0);
#endif
}

#ifdef _WIN32
/* opens the real editor in a window, twice since hosts close and reopen editors */
static void testEditor(void){
  const clap_plugin_t* p=create();
  const clap_plugin_gui_t* gui=p->get_extension(p,CLAP_EXT_GUI); CHECK(gui);
  for(int i=0;i<2;i++){
    uint32_t w=0,h=0;
    CHECK(gui->create(p,CLAP_WINDOW_API_WIN32,false) && gui->get_size(p,&w,&h) && w>0 && h>0);
    HWND window=CreateWindowExA(0,"STATIC","t",WS_OVERLAPPEDWINDOW,0,0,w,h,0,0,0,0); CHECK(window);
    clap_window_t parent={0}; parent.api=CLAP_WINDOW_API_WIN32; parent.win32=window;
    CHECK(gui->set_parent(p,&parent) && gui->show(p));
    ShowWindow(window,SW_SHOW);
    for(DWORD start=GetTickCount(); GetTickCount()-start<1000; Sleep(5)){
      MSG message; while(PeekMessageA(&message,0,0,0,PM_REMOVE)){TranslateMessage(&message); DispatchMessageA(&message);}
    }
    CHECK(GetWindow(window,GW_CHILD));
    gui->destroy(p); DestroyWindow(window);
  }
  destroy(p);
}
#endif

int main(int argc, char** argv){
  void* so=dlopen(argv[1],RTLD_NOW); CHECK(so);
  const clap_plugin_entry_t* entry=dlsym(so,"clap_entry"); CHECK(entry && entry->init(argv[1]));
  factory=entry->get_factory(CLAP_PLUGIN_FACTORY_ID);

#ifdef SMOKE_TRANSVERB
  /* every quality mode, in the normal and the TOMSOUND processing, an octave up; then frozen; then state */
  enum { kBsize = 0, kSpeed1 = 1, kQuality = 10, kTomsound = 11, kFreeze = 12 };  /* from transverb-base.h */
  for (int quality=0; quality<3; quality++) for (int tom=0; tom<2; tom++) {
    const clap_plugin_t* t=create(); setParam(t,kQuality,quality); setParam(t,kTomsound,tom); setParam(t,kSpeed1,1);
    run(t,0,120,0); setParam(t,kFreeze,1); run(t,0,120,0); destroy(t);
  }
  const clap_plugin_t* p=create(); setParam(p,kBsize,1000); setParam(p,kQuality,1);
  const clap_plugin_state_t* state=p->get_extension(p,CLAP_EXT_STATE);
  clap_ostream_t os={0,bwrite}; CHECK(state->save(p,&os)); destroy(p);
  p=create(); state=p->get_extension(p,CLAP_EXT_STATE);
  clap_istream_t is={0,bread}; CHECK(state->load(p,&is));
  CHECK(getParam(p,kBsize)==1000 && getParam(p,kQuality)==1);
  memset(blob.data,0x5a,blob.size); blob.pos=0; CHECK(!state->load(p,&is));
  CHECK(getParam(p,kBsize)==1000);
  destroy(p);
#elif defined(SMOKE_GENERIC)
  /* plugins without their own checks: audio with transport, and a state round trip */
  const clap_plugin_t* p=create(); run(p,0,120,0);
  const clap_plugin_state_t* state=p->get_extension(p,CLAP_EXT_STATE);
  clap_ostream_t os={0,bwrite}; CHECK(state->save(p,&os)); destroy(p);
  p=create(); state=p->get_extension(p,CLAP_EXT_STATE);
  clap_istream_t is={0,bread}; CHECK(state->load(p,&is));
  memset(blob.data,0x5a,blob.size); blob.pos=0; CHECK(!state->load(p,&is));
  destroy(p);
#elif defined(SMOKE_SCRUBBY)
  /* audio with transport, then frozen, and a state round trip of changed values */
  enum { kSeekRange = 0, kFreeze = 1, kSpeedMode = 9 };  /* from scrubby.h */
  const clap_plugin_t* p=create(); run(p,0,120,0);
  setParam(p,kFreeze,1); run(p,0,120,0); setParam(p,kFreeze,0);
  setParam(p,kSeekRange,1000); setParam(p,kSpeedMode,1);
  const clap_plugin_state_t* state=p->get_extension(p,CLAP_EXT_STATE);
  clap_ostream_t os={0,bwrite}; CHECK(state->save(p,&os)); destroy(p);
  p=create(); state=p->get_extension(p,CLAP_EXT_STATE);
  clap_istream_t is={0,bread}; CHECK(state->load(p,&is));
  CHECK(getParam(p,kSeekRange)==1000 && getParam(p,kSpeedMode)==1);
  memset(blob.data,0x5a,blob.size); blob.pos=0; CHECK(!state->load(p,&is));
  CHECK(getParam(p,kSeekRange)==1000);
  destroy(p);
#else
  /* transport: with tempo sync, the host tempo changes the output */
  static float at120[kBlocks*kFrames], at90[kBlocks*kFrames];
  const clap_plugin_t* p=create(); setParam(p,kDivisor,8); setParam(p,kTempoSync,1); setParam(p,kTempoAuto,1); run(p,0,120,at120); destroy(p);
  p=create(); setParam(p,kDivisor,8); setParam(p,kTempoSync,1); setParam(p,kTempoAuto,1); run(p,0,90,at90); destroy(p);
  CHECK(memcmp(at120,at90,sizeof(at120))!=0);

  /* MIDI: in trigger mode the divisor sits at its minimum until a note arrives */
  p=create(); setParam(p,kMidiMode,1); run(p,0,0,0);
  double idle=getParam(p,kDivisor);
  clap_event_midi_t noteOn={{sizeof(noteOn),0,CLAP_CORE_EVENT_SPACE_ID,CLAP_EVENT_MIDI,0},0,{0x90,72,100}};
  run(p,&noteOn.header,0,0);
  CHECK(getParam(p,kDivisor)>idle);

  /* repeating a held note that is not the newest must not corrupt the note queue (asserts in debug builds) */
  const unsigned char notes[]={60,64,60};
  for(int i=0;i<3;i++){noteOn.data[1]=notes[i]; run(p,&noteOn.header,0,0);}

  /* state: a new instance gets the saved values, and junk is rejected */
  setParam(p,kDivisor,42); setParam(p,kMidiMode,1);
  const clap_plugin_state_t* state=p->get_extension(p,CLAP_EXT_STATE);
  clap_ostream_t os={0,bwrite}; CHECK(state->save(p,&os)); destroy(p);
  p=create(); state=p->get_extension(p,CLAP_EXT_STATE);
  clap_istream_t is={0,bread}; CHECK(state->load(p,&is));
  CHECK(getParam(p,kDivisor)==42 && getParam(p,kMidiMode)==1);
  memset(blob.data,0x5a,blob.size); blob.pos=0; CHECK(!state->load(p,&is));
  CHECK(getParam(p,kDivisor)==42);
  destroy(p);
#endif

#ifdef _WIN32
  testEditor();
#endif
  entry->deinit();
  puts("smoke test OK"); return 0;
}
