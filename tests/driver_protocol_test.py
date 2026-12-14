# Exercise production parser functions with deterministic transport mocks.
import pathlib
import subprocess
import tempfile

root = pathlib.Path(__file__).resolve().parents[1]
def extract(path, marker):
    source = (root / path).read_text()
    start = source.index(marker)
    end = source.index("{", start) + 1
    depth = 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]

pre = r'''
#include <assert.h>
#include <stdint.h>
#include <limits.h>
#include <errno.h>
#include <string.h>
#include <stdio.h>
#define LIBUSB_ERROR_TIMEOUT -7
#define FN_INTERNAL
#define FN_ERROR(...) ((void)0)
#define FN_INFO(...) ((void)0)
#define FN_WARNING(...) ((void)0)
#define FN_SPEW(...) ((void)0)
#define FN_FLOOD(...) ((void)0)
#define FN_DEBUG(...) ((void)0)
#define fn_le16(x) (x)
#define fn_le32(x) (x)
#define usleep(x) ((void)0)
typedef struct {int dummy;} freenect_context;
typedef struct device freenect_device;
typedef struct {freenect_device *parent;} fnusb_dev;
typedef struct {uint32_t magic; uint16_t channel,window; uint32_t unknown; uint8_t samples[512];} audio_in_block;
typedef struct {uint16_t in_window,last_seen_window[10];int32_t *mic_buffer[4];int16_t *cancelled_buffer;void *in_unknown;} audio_stream;
struct device {freenect_context *parent;audio_stream audio;void (*audio_in_cb)(freenect_device*,int,int32_t*,int32_t*,int32_t*,int32_t*,int16_t*,void*);fnusb_dev usb_cam;uint16_t cam_tag;uint32_t audio_tag;};
typedef struct {uint8_t magic[2];uint16_t len,cmd,tag;} cam_hdr;
typedef struct {uint32_t magic,tag,bytes,cmd,addr,unk;} bootloader_command;
typedef struct {uint32_t magic;uint16_t ver_minor,ver_major,ver_release,ver_patch;uint32_t base_addr,size,entry_addr;} firmware_header;
typedef struct {uint32_t magic,tag,status;} bootloader_status_code;
static int bulk_calls,bulk_short,bulk_status,ack_count,fail_ack,control_calls,control_mode;
static int fnusb_bulk(fnusb_dev *d,int ep,unsigned char *b,int len,int *n){
    bulk_calls++;
    if(ep==0x81){ack_count++;bootloader_status_code s={0x0a6fe000,d->parent->audio_tag,(uint32_t)(bulk_status || (fail_ack && ack_count==fail_ack))};memcpy(b,&s,sizeof(s));*n=bulk_short?4:sizeof(s);}
    else *n=len;
    return 0;
}
static void dump_bl_cmd(freenect_context *c,bootloader_command b){(void)c;(void)b;}
static int fnusb_control(fnusb_dev *d,int type,int req,int val,int index,uint8_t *buf,int len){
    static cam_hdr sent;
    control_calls++;
    if(type==0x40){memcpy(&sent,buf,sizeof(sent));return control_mode==1?len-1:len;}
    if(control_mode==2)return -7;
    if(control_mode==3)return 4;
    if(control_mode==6)return 0;
    if(control_mode==7)return 0x200;
    sent.magic[0]=0x52;sent.magic[1]=0x42;sent.len=1;
    if(control_mode==4){memcpy(buf,&sent,sizeof(sent));return 11;}
    if(control_mode==5){sent.len=0;memcpy(buf,&sent,sizeof(sent));return 8;}
    memcpy(buf,&sent,sizeof(sent));buf[8]=0x34;buf[9]=0x12;return 10;
}
'''
post = r'''
int main(void){
    freenect_context c={0};freenect_device d={0};d.parent=&c;d.usb_cam.parent=&d;fnusb_dev u={&d};
    audio_in_block a={0};a.magic=0x80000080;a.window=2;
    assert(sizeof(a)==524);
    for(unsigned i=0;i<=65535;i++){if(i>=1&&i<=9)continue;a.channel=i;iso_in_callback(&d,(uint8_t*)&a,sizeof(a));}
    assert(d.audio.in_window==0);
    int32_t mic[4][256]={{0}};int16_t cancelled[256]={0};
    for(int i=0;i<4;i++)d.audio.mic_buffer[i]=mic[i];
    d.audio.cancelled_buffer=cancelled;
    memset(a.samples,0x42,sizeof(a.samples));
    for(int i=1;i<=9;i++){a.channel=i;iso_in_callback(&d,(uint8_t*)&a,sizeof(a));assert(d.audio.last_seen_window[i-1]==2);}
    assert(cancelled[0]==0x4242&&mic[3][255]==0x42424242);
    uint16_t cmd=0,reply=0;
    assert(send_cmd(&d,1,NULL,2,&reply,2)<0);
    assert(send_cmd(&d,1,&cmd,2,&reply,-1)<0);
    assert(control_calls==0);
    for(int i=1;i<=4;i++){control_mode=i;assert(send_cmd(&d,1,&cmd,2,&reply,2)<0);assert(d.cam_tag==0);}
    for(int mode=6;mode<=7;mode++){int before=control_calls;control_mode=mode;assert(send_cmd(&d,1,&cmd,2,&reply,2)==LIBUSB_ERROR_TIMEOUT);assert(control_calls-before==101&&d.cam_tag==0);}
    control_mode=0;assert(send_cmd(&d,1,&cmd,2,&reply,2)==2);assert(reply==0x1234&&d.cam_tag==1);
    control_mode=0;assert(read_register(&d,1)==UINT16_MAX);assert(read_cmos_register(&d,1)==UINT16_MAX);
    control_mode=5;assert(write_register(&d,1,2)<0);
    errno=0;assert(upload_firmware_from_memory(&u,NULL,0)<0);
    firmware_header h={0};h.size=sizeof(h)+1;
    assert(upload_firmware_from_memory(&u,(unsigned char*)&h,sizeof(h))<0);
    h.size=sizeof(h);h.base_addr=UINT32_MAX-1;
    assert(upload_firmware_from_memory(&u,(unsigned char*)&h,sizeof(h))<0);
    assert(bulk_calls==0);
    bulk_short=1;assert(get_reply(&u)<0);
    bulk_short=0;assert(get_reply(&u)==0);
    bulk_status=1;assert(get_reply(&u)==-EIO);bulk_status=0;
    h.base_addr=0x80000;h.entry_addr=h.base_addr;h.magic=0xCA77F00D;
    bulk_calls=ack_count=0;fail_ack=1;assert(upload_firmware_from_memory(&u,(unsigned char*)&h,sizeof(h))==-EIO);assert(bulk_calls==3);
    bulk_calls=ack_count=0;fail_ack=2;assert(upload_firmware_from_memory(&u,(unsigned char*)&h,sizeof(h))==-EIO);assert(bulk_calls==5);
    bulk_calls=ack_count=0;fail_ack=0;assert(upload_firmware_from_memory(&u,(unsigned char*)&h,sizeof(h))==0);assert(bulk_calls==5);
    puts("Malformed audio channels, control transfers and firmware inputs passed");
    return 0;
}
'''
with tempfile.TemporaryDirectory() as td:
    src = pathlib.Path(td) / "protocol.c"
    exe = pathlib.Path(td) / "protocol"
    src.write_text(pre + "\n" + "\n".join([
        extract("src/audio.c", "static void iso_in_callback("),
        extract("src/flags.c", "FN_INTERNAL int send_cmd("),
        extract("src/flags.c", "FN_INTERNAL uint16_t read_register("),
        extract("src/flags.c", "FN_INTERNAL int write_register("),
        extract("src/flags.c", "FN_INTERNAL uint16_t read_cmos_register("),
        extract("src/loader.c", "static int get_reply("),
        extract("src/loader.c", "FN_INTERNAL int upload_firmware_from_memory("),
    ]) + post)
    subprocess.run(["cc", "-std=c99", "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer", str(src), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True, timeout=30)
