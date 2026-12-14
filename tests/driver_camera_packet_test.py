# Deterministic camera packet replay and randomized parser stress.
import pathlib, subprocess, tempfile
root = pathlib.Path(__file__).resolve().parents[1]
source = (root / "src/cameras.c").read_text()
a = source.index("struct pkt_hdr {")
b = source.index("static int stream_init(", a)
production = source[a:b]
pre = r'''
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
typedef struct {int dummy;} freenect_context;
typedef int freenect_loglevel;
enum {LL_INFO,LL_NOTICE,LL_WARNING,LL_SPEW};
#define FN_LOG(...) ((void)0)
#define FN_FLOOD(...) ((void)0)
#define FN_SPEW(...) ((void)0)
#define FN_DEBUG(...) ((void)0)
#define fn_le32(x) (x)
typedef void (*freenect_chunk_cb)(void*,void*,int,int,void*);
typedef struct {
 int running; uint8_t flag; int synced; uint8_t seq;
 int got_pkts,pkt_num,pkts_per_frame,pkt_size,frame_size,last_pkt_size,valid_pkts;
 unsigned int lost_pkts; int valid_frames,variable_length;
 uint32_t last_timestamp,timestamp;
 int split_bufs; void *lib_buf,*usr_buf; uint8_t *raw_buf; void *proc_buf;
} packet_stream;
'''
post = r'''
static uint32_t state=0x12345678;
static uint32_t rnd(void){state^=state<<13;state^=state>>17;state^=state<<5;return state;}
static int packet(freenect_context *c,packet_stream *s,uint8_t flag,uint8_t seq,int payload){
 uint8_t bytes[64]={0};struct pkt_hdr h={{'R','B'},0,flag,0,seq,0,0,123};
 memcpy(bytes+1,&h,sizeof(h));memset(bytes+1+sizeof(h),0x42,payload);
 return stream_process(c,s,bytes+1,sizeof(h)+payload,0,0);
}
int main(void){
 freenect_context c={0};uint8_t raw[24];
 packet_stream s={0};s.flag=0x70;s.raw_buf=raw;s.pkt_size=8;s.pkts_per_frame=3;s.frame_size=24;s.last_pkt_size=8;
 memset(raw,0xff,sizeof(raw));
 assert(packet(&c,&s,0x71,254,8)==0);
 assert(packet(&c,&s,0x72,255,3)==0);
 assert(packet(&c,&s,0x75,0,8)==24);
 assert(s.timestamp==123&&s.valid_pkts==3);
 for(int i=11;i<16;i++)assert(raw[i]==0);
 assert(stream_process(&c,&s,0,24,0,0)==0);
 s.synced=1;s.pkt_num=99;s.seq=1;
 assert(packet(&c,&s,0x72,1,8)==0&&!s.synced);
 for(int mode=0;mode<2;mode++){
  s.variable_length=mode;s.synced=0;
  for(int i=0;i<200000;i++){
   uint8_t bytes[64];for(int j=0;j<64;j++)bytes[j]=(uint8_t)rnd();
   bytes[1]='R';bytes[2]='B';bytes[4]=(uint8_t)(0x70+(rnd()%8));
   int len=(int)(rnd()%63);
   int n=stream_process(&c,&s,bytes+1,len,0,0);
   assert(n>=0&&n<=24);
  }
 }
 puts("Camera replay and 400000 randomized packets passed");
 return 0;
}
'''
with tempfile.TemporaryDirectory() as td:
    src = pathlib.Path(td)/"camera.c"
    exe = pathlib.Path(td)/"camera"
    src.write_text(pre+production+post)
    subprocess.run(["cc","-std=c11","-g","-fsanitize=address,undefined","-fno-omit-frame-pointer",str(src),"-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=60)
