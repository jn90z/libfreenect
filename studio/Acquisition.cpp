// SPDX-License-Identifier: Apache-2.0
#include "Acquisition.hpp"
#include <libfreenect.h>
#include <libfreenect_registration.h>
#include <algorithm>
#include <exception>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
struct KinectDevice {
    freenect_context* ctx = nullptr;
    freenect_device* dev = nullptr;
    bool depthRunning = false, videoRunning = false;
    bool infrared = false;
    uint64_t depthFrames=0, videoFrames=0;
    std::shared_ptr<const cv::Mat> ir,depth,rgb;
    FramePool depthPool,videoPool;
    FramePairer pairer;
    Recorder* recorder=nullptr;
    uint32_t maxSkew=0;
    uint64_t poolDrops=0, pairingSession=0;
    std::exception_ptr callbackError;
    void pair(bool isDepth,const std::shared_ptr<const cv::Mat>& image,uint32_t ts){
        const auto session=recorder->session();
        if(session!=pairingSession){pairer.clear();pairingSession=session;}
        if(!session)return;
        pairer.push(isDepth,{image,ts},maxSkew,[this,session](const TimedFrame& d,const TimedFrame& v){recorder->capture(*d.image,*v.image,d.timestamp,v.timestamp,infrared,session);});
    }
    uint32_t depthTime = 0, rgbTime = 0;
    int tilt = 0;
    int close() noexcept {
        // Detach application callbacks before attempting any shutdown.
        // Failed close retains driver ownership and can be retried safely.
        if(dev){
            freenect_set_depth_callback(dev,nullptr);
            freenect_set_video_callback(dev,nullptr);
            freenect_set_user(dev,nullptr);
            int res=freenect_close_device(dev);
            if(res<0)return res;
            dev=nullptr;
        }
        if(ctx){
            int res=freenect_shutdown(ctx);
            if(res<0)return res;
            ctx=nullptr;
        }
        return 0;
    }
    ~KinectDevice() {
        // No further event processing after an unrecoverable shutdown.
        // Keep driver-owned allocations intact rather than free active transfers.
        if(close()<0 && close()<0){
            std::cerr<<"USB shutdown failed after retry; driver resources retained until process exit\\n";
            std::terminate();
        }
    }
    static void check(int result, const char* message) {
        if (result < 0) throw std::runtime_error(message);
    }
    static void depthCallback(freenect_device* d, void* data, uint32_t ts) {
        auto* s = static_cast<KinectDevice*>(freenect_get_user(d));
        if(!s||s->callbackError)return;
        try {
        auto slot=s->depthPool.acquire(480,640,CV_16UC1);
        if(!slot){++s->poolDrops;return;}
        cv::Mat(480,640,CV_16UC1,data).copyTo(*slot);s->depth=slot;
        s->depthTime=ts;++s->depthFrames;s->pair(true,s->depth,ts);
        }catch(...){s->callbackError=std::current_exception();}
    }
    static void videoCallback(freenect_device* d, void* data, uint32_t ts) {
        auto* s = static_cast<KinectDevice*>(freenect_get_user(d));
        if(!s||s->callbackError)return;
        try {
        auto slot=s->videoPool.acquire(s->infrared?488:480,640,s->infrared?CV_8UC1:CV_8UC3);
        if(!slot){++s->poolDrops;return;}
        if(s->infrared){cv::Mat(488,640,CV_8UC1,data).copyTo(*slot);s->ir=slot;}
        else {cv::cvtColor(cv::Mat(480,640,CV_8UC3,data),*slot,cv::COLOR_RGB2BGR);s->rgb=slot;}
        s->rgbTime=ts;++s->videoFrames;s->pair(false,slot,ts);
        }catch(...){s->callbackError=std::current_exception();}
    }
    void open(int index, bool motor) {
        check(freenect_init(&ctx, nullptr), "USB initialization failed");
        freenect_select_subdevices(ctx, static_cast<freenect_device_flags>(
            FREENECT_DEVICE_CAMERA | (motor ? FREENECT_DEVICE_MOTOR : 0)));
        int count = freenect_num_devices(ctx);
        std::cout << "Kinect devices: " << count << '\n';
        if (index < 0 || index >= count) throw std::runtime_error("Invalid device index or no Kinect detected");
        check(freenect_open_device(ctx, &dev, index), "Cannot open Kinect; check power and USB driver");
        freenect_set_user(dev, this);
        freenect_set_depth_callback(dev, depthCallback);
        freenect_set_video_callback(dev, videoCallback);
        check(freenect_set_depth_mode(dev, freenect_find_depth_mode(FREENECT_RESOLUTION_MEDIUM, FREENECT_DEPTH_MM)), "Depth mode failed");
        check(freenect_set_video_mode(dev, freenect_find_video_mode(FREENECT_RESOLUTION_MEDIUM, FREENECT_VIDEO_RGB)), "RGB mode failed");
        check(freenect_start_depth(dev), "Depth start failed"); depthRunning = true;
        check(freenect_start_video(dev), "RGB start failed"); videoRunning = true;
    }
    void switchVideo() {
        // IR and RGB share a stream; stop both streams before changing modes.
        check(freenect_stop_video(dev),"Video stop failed"); videoRunning=false;
        check(freenect_stop_depth(dev),"Depth stop failed"); depthRunning=false;
        infrared=!infrared; rgb.reset(); ir.reset(); depth.reset();pairer.clear();
        check(freenect_set_video_mode(dev,freenect_find_video_mode(FREENECT_RESOLUTION_MEDIUM,infrared?FREENECT_VIDEO_IR_8BIT:FREENECT_VIDEO_RGB)),"Video mode change failed");
        check(freenect_start_depth(dev),"Depth restart failed"); depthRunning=true;
        check(freenect_start_video(dev),"Video restart failed"); videoRunning=true;
    }
    std::shared_ptr<const ColorRegistration> colorRegistration() const {
        auto raw=freenect_copy_registration(dev);
        struct Cleanup { freenect_registration& r; ~Cleanup(){freenect_destroy_registration(&r);} } cleanup{raw};
        if(!raw.registration_table||!raw.depth_to_rgb_shift)return {};
        auto r=std::make_shared<ColorRegistration>();
        r->offset=raw.reg_pad_info.start_lines*480;
        r->coordinates.reserve(640*480);
        for(int i=0;i<640*480;++i)r->coordinates.emplace_back(raw.registration_table[i][0],raw.registration_table[i][1]);
        r->shifts.assign(raw.depth_to_rgb_shift,raw.depth_to_rgb_shift+FREENECT_DEPTH_MM_MAX_VALUE);
        return r;
    }
    CloudCalibration calibration() const {
        double x0,y0,x1,y1;
        freenect_camera_to_world(dev,0,0,1000,&x0,&y0);
        freenect_camera_to_world(dev,1,1,1000,&x1,&y1);
        return {x0/1000.0,y0/1000.0,(x1-x0)/1000.0,(y1-y0)/1000.0};
    }
};

}
int Acquisition::probe(){
    KinectDevice d;
    KinectDevice::check(freenect_init(&d.ctx,nullptr),"USB initialization failed");
    return freenect_num_devices(d.ctx);
}
void Acquisition::start(int index,bool motor,uint32_t maxSkew){
    if(worker_.joinable()) throw std::logic_error("Acquisition already started");
    stopping_=false;
    {std::lock_guard<std::mutex> lock(mutex_); error_.clear(); latest_={}; commands_.clear();}
    worker_=std::thread(&Acquisition::run,this,index,motor,maxSkew);
}
void Acquisition::stop(){stopping_=true;if(worker_.joinable()) worker_.join();}
bool Acquisition::command(char key){
    std::lock_guard<std::mutex> lock(mutex_);
    if(stopping_||commands_.size()>=16) return false;
    commands_.push_back(key); return true;
}
FrameSnapshot Acquisition::snapshot() const {std::lock_guard<std::mutex> lock(mutex_);return latest_;}
std::string Acquisition::error() const {std::lock_guard<std::mutex> lock(mutex_);return error_;}
void Acquisition::run(int index,bool motor,uint32_t maxSkew){
    try {
        KinectDevice d;d.recorder=&recorder_;d.maxSkew=maxSkew;d.open(index,motor);
        const auto calibration=d.calibration();
        const auto registration=d.colorRegistration();
        auto lastFrame=std::chrono::steady_clock::now();
        uint64_t previous=0;
        while(!stopping_){
            std::deque<char> commands;
            {std::lock_guard<std::mutex> lock(mutex_);commands.swap(commands_);}
            for(char key:commands){
                if(key=='i'){
                    d.switchVideo();
                    lastFrame=std::chrono::steady_clock::now();
                    std::lock_guard<std::mutex> lock(mutex_);latest_={};latest_.infrared=d.infrared;
                } else if(motor&&(key=='w'||key=='x')){
                    d.tilt=std::max(-30,std::min(30,d.tilt+(key=='w'?5:-5)));
                    if(freenect_set_tilt_degs(d.dev,d.tilt)<0) std::cerr<<"Tilt command failed\n";
                } else if(motor&&key>='1'&&key<='3'){
                    if(freenect_set_led(d.dev,static_cast<freenect_led_options>(key-'0'))<0) std::cerr<<"LED command failed\n";
                }
            }
            timeval timeout{};timeout.tv_usec=10000;
            KinectDevice::check(freenect_process_events_timeout(d.ctx,&timeout),"USB event processing failed");
            if(d.callbackError)std::rethrow_exception(d.callbackError);
            if(d.depthFrames!=previous){
                previous=d.depthFrames;lastFrame=std::chrono::steady_clock::now();
            }
            if(std::chrono::steady_clock::now()-lastFrame>std::chrono::seconds(5)) throw std::runtime_error("No depth frames for five seconds");
            {std::lock_guard<std::mutex> lock(mutex_);
             latest_={d.depth,d.rgb,d.ir,d.depthFrames,d.videoFrames,d.depthTime,d.rgbTime,d.infrared,calibration,d.poolDrops,d.pairer.discarded(),registration};}
        }
        if(d.close()<0)throw std::runtime_error("USB shutdown failed; retrying during cleanup");
    } catch(const std::exception& e){std::lock_guard<std::mutex> lock(mutex_);error_=e.what();}
    stopping_=true;
}
