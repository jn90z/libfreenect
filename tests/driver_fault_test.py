# Run selected production function bodies with deterministic mocked libusb calls.
import pathlib, subprocess, tempfile
root=pathlib.Path(__file__).resolve().parents[1]
def extract(path, marker):
    s=(root/path).read_text()
    start=s.index(marker)
    brace=s.index("{",start)
    depth=1
    end=brace+1
    while depth:
        depth+=(s[end]=="{")-(s[end]=="}")
        end+=1
    return s[start:end]
pre=r'''
#include <stdlib.h>
#include <stdint.h>
#include <limits.h>
#include <assert.h>
#include <stddef.h>
#include <sys/time.h>
#define FN_INTERNAL
#define FN_SPEW(...) ((void)0)
#define FN_WARNING(...) ((void)0)
#define FN_FLOOD(...) ((void)0)
#define FN_ERROR(...) ((void)0)
#define LIBUSB_ERROR_INVALID_PARAM -2
#define LIBUSB_ERROR_NO_MEM -11
#define LIBUSB_ERROR_IO -1
#define LIBUSB_ERROR_INTERRUPTED -10
#define LIBUSB_ERROR_TIMEOUT -7
typedef struct { int ctx; } usb_ctx;
typedef struct { usb_ctx usb; } freenect_context;
typedef struct { int running; } stream;
typedef struct { int valid_frames,synced,split_bufs,frame_size,pkt_size,last_pkt_size,pkts_per_frame; void *usr_buf,*lib_buf,*proc_buf; uint8_t *raw_buf; } packet_stream;
typedef struct { freenect_context *parent; stream depth,video; int registration; } freenect_device;
typedef struct { freenect_device *parent; void *dev; } fnusb_dev;
typedef void (*fnusb_iso_cb)(void);
struct libusb_transfer { int unused; };
typedef struct { fnusb_dev *parent; fnusb_iso_cb cb; int num_xfers,pkts,len,dead,dead_xfers; uint8_t *buffer; struct libusb_transfer **xfers; } fnusb_isoc_stream;
static int depth_stop_error,video_stop_error;
static int allocation_fail,alloc_count,fail_at,transfer_fail,submit_fail,live,depth_stops,video_stops,destroys;
static void *test_malloc(size_t n){return (allocation_fail||(++alloc_count==fail_at))?NULL:malloc(n);}
static void *test_calloc(size_t n,size_t s){return allocation_fail?NULL:calloc(n,s);}
static struct libusb_transfer *libusb_alloc_transfer(int n){(void)n;if(transfer_fail)return NULL;live++;return calloc(1,sizeof(struct libusb_transfer));}
static void libusb_free_transfer(struct libusb_transfer *p){assert(p);live--;free(p);}
#define libusb_fill_iso_transfer(...) ((void)0)
#define libusb_set_iso_packet_lengths(...) ((void)0)
static int libusb_submit_transfer(struct libusb_transfer *p){assert(p);return submit_fail?-1:0;}
static fnusb_isoc_stream *pending;
static int event_failure,event_stall,cancel_calls;
static int libusb_cancel_transfer(struct libusb_transfer *p){assert(p);cancel_calls++;return 0;}
static int libusb_handle_events_timeout(int ctx,struct timeval *tv){
    (void)ctx;(void)tv;
    if(event_failure)return LIBUSB_ERROR_IO;
    if(!event_stall&&pending->dead_xfers<pending->num_xfers)pending->dead_xfers++;
    return 0;
}
static int freenect_stop_depth(freenect_device *d){depth_stops++;if(depth_stop_error)return depth_stop_error;d->depth.running=0;return 0;}
static int freenect_stop_video(freenect_device *d){video_stops++;if(video_stop_error)return video_stop_error;d->video.running=0;return 0;}
static void freenect_destroy_registration(int *r){(void)r;destroys++;}
#define malloc test_malloc
#define calloc test_calloc
'''
post=r'''
int main(void){
    freenect_context ctx={0};freenect_device d={0};d.parent=&ctx;
    fnusb_dev dev={&d,0};fnusb_isoc_stream s={0};
    assert(fnusb_start_iso(&dev,&s,0,0,0,2,4)==LIBUSB_ERROR_INVALID_PARAM);
    allocation_fail=1;assert(fnusb_start_iso(&dev,&s,0,0,2,2,4)==LIBUSB_ERROR_NO_MEM);assert(!s.buffer&&!s.xfers);
    allocation_fail=0;transfer_fail=1;assert(fnusb_start_iso(&dev,&s,0,0,2,2,4)==LIBUSB_ERROR_IO);assert(!s.buffer&&!s.xfers&&!live);
    transfer_fail=0;submit_fail=1;assert(fnusb_start_iso(&dev,&s,0,0,2,2,4)==LIBUSB_ERROR_IO);assert(!s.buffer&&!s.xfers&&!live);
    submit_fail=0;
    assert(fnusb_start_iso(&dev,&s,0,0,2,2,4)==0);
    pending=&s;event_failure=1;
    assert(fnusb_stop_iso(&dev,&s)==LIBUSB_ERROR_IO);assert(s.buffer&&s.xfers&&live==2);
    event_failure=0;event_stall=1;
    assert(fnusb_stop_iso(&dev,&s)==LIBUSB_ERROR_TIMEOUT);assert(s.buffer&&s.xfers&&live==2);
    event_stall=0;assert(fnusb_stop_iso(&dev,&s)==0);assert(!s.buffer&&!s.xfers&&!live);
    assert(fnusb_stop_iso(&dev,&s)==0);
    packet_stream ps={0};ps.pkt_size=16;
    alloc_count=0;fail_at=1;assert(stream_init(&ctx,&ps,32,64)<0);assert(!ps.lib_buf&&!ps.proc_buf);
    alloc_count=0;fail_at=2;assert(stream_init(&ctx,&ps,32,64)<0);assert(!ps.lib_buf&&!ps.proc_buf&&!ps.raw_buf);
    fail_at=0;assert(stream_init(&ctx,&ps,32,64)==0);assert(ps.pkts_per_frame==2);stream_freebufs(&ctx,&ps);
    uint8_t external[64];ps.usr_buf=external;assert(stream_init(&ctx,&ps,0,64)==0);stream_freebufs(&ctx,&ps);assert(ps.usr_buf==external);
    d.depth.running=d.video.running=1;assert(freenect_camera_teardown(&d)==0);
    assert(depth_stops==1&&video_stops==1&&destroys==1);
    d.depth.running=d.video.running=1;depth_stop_error=-7;
    assert(freenect_camera_teardown(&d)==-7);assert(d.depth.running&&!d.video.running&&destroys==1);
    depth_stop_error=0;assert(freenect_camera_teardown(&d)==0);assert(!d.depth.running&&destroys==2);
    return 0;
}
'''
with tempfile.TemporaryDirectory() as td:
    src=pathlib.Path(td)/"fault.c"
    exe=pathlib.Path(td)/"fault"
    src.write_text(pre+extract("src/usb_libusb10.c","FN_INTERNAL int fnusb_start_iso(")+"\n"+extract("src/usb_libusb10.c","FN_INTERNAL int fnusb_stop_iso(")+"\n"+extract("src/cameras.c","FN_INTERNAL int freenect_camera_teardown(")+"\n"+extract("src/cameras.c","static int stream_init(")+"\n"+extract("src/cameras.c","static void stream_freebufs(")+post)
    subprocess.run(["cc","-std=c99","-g","-fsanitize=address,undefined",str(src),"-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
