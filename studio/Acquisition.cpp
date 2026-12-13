// SPDX-License-Identifier: Apache-2.0
#include "Acquisition.hpp"
#include <libfreenect.h>
#include <libfreenect_registration.h>
#include <algorithm>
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
    cv::Mat ir;
    cv::Mat depth, rgb;
    uint32_t depthTime = 0, rgbTime = 0;
    int tilt = 0;
    ~KinectDevice() {
        if (dev) {
            if (videoRunning) freenect_stop_video(dev);
            if (depthRunning) freenect_stop_depth(dev);
            freenect_close_device(dev);
        }
        if (ctx) freenect_shutdown(ctx);
    }
    static void check(int result, const char* message) {
        if (result < 0) throw std::runtime_error(message);
    }
    static void depthCallback(freenect_device* d, void* data, uint32_t ts) {
        auto* s = static_cast<KinectDevice*>(freenect_get_user(d));
        s->depth = cv::Mat(480, 640, CV_16UC1, data).clone();
        s->depthTime = ts; ++s->depthFrames;
    }
    static void videoCallback(freenect_device* d, void* data, uint32_t ts) {
        auto* s = static_cast<KinectDevice*>(freenect_get_user(d));
        if(s->infrared) s->ir = cv::Mat(488,640,CV_8UC1,data).clone();
        else { cv::Mat fresh; cv::cvtColor(cv::Mat(480, 640, CV_8UC3, data), fresh, cv::COLOR_RGB2BGR); s->rgb=std::move(fresh); }
        s->rgbTime = ts; ++s->videoFrames;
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
        infrared=!infrared; rgb.release(); ir.release(); depth.release();
        check(freenect_set_video_mode(dev,freenect_find_video_mode(FREENECT_RESOLUTION_MEDIUM,infrared?FREENECT_VIDEO_IR_8BIT:FREENECT_VIDEO_RGB)),"Video mode change failed");
        check(freenect_start_depth(dev),"Depth restart failed"); depthRunning=true;
        check(freenect_start_video(dev),"Video restart failed"); videoRunning=true;
    }
    void saveCloud(const std::string& path) {
        if (depth.empty()) { std::cerr << "No depth frame yet\n"; return; }
        std::vector<cv::Vec3d> points;
        for (int y=0; y<depth.rows; ++y) for (int x=0; x<depth.cols; ++x) {
            const int z = depth.at<uint16_t>(y,x);
            if (z <= 0 || z >= 10000) continue;
            double wx, wy;
            freenect_camera_to_world(dev,x,y,z,&wx,&wy);
            points.emplace_back(wx/1000.0,wy/1000.0,z/1000.0);
        }
        std::ofstream out(path);
        if (!out) throw std::runtime_error("Cannot create PLY file");
        out << "ply\nformat ascii 1.0\ncomment coordinates in meters\n"
            << "element vertex " << points.size() << "\nproperty float x\nproperty float y\nproperty float z\nend_header\n";
        for (const auto& p: points) out << p[0] << ' ' << p[1] << ' ' << p[2] << '\n';
        if (!out) throw std::runtime_error("PLY write failed");
        std::cout << "Saved " << points.size() << " points to " << path << '\n';
    }
};

}
int Acquisition::probe(){
    KinectDevice d;
    KinectDevice::check(freenect_init(&d.ctx,nullptr),"USB initialization failed");
    return freenect_num_devices(d.ctx);
}
void Acquisition::start(int index,bool motor){
    if(worker_.joinable()) throw std::logic_error("Acquisition already started");
    stopping_=false;
    {std::lock_guard<std::mutex> lock(mutex_); error_.clear(); latest_={}; commands_.clear();}
    worker_=std::thread(&Acquisition::run,this,index,motor);
}
void Acquisition::stop(){stopping_=true;if(worker_.joinable()) worker_.join();}
bool Acquisition::command(char key){
    std::lock_guard<std::mutex> lock(mutex_);
    if(stopping_||commands_.size()>=16) return false;
    commands_.push_back(key); return true;
}
FrameSnapshot Acquisition::snapshot() const {std::lock_guard<std::mutex> lock(mutex_);return latest_;}
std::string Acquisition::error() const {std::lock_guard<std::mutex> lock(mutex_);return error_;}
void Acquisition::run(int index,bool motor){
    try {
        KinectDevice d; d.open(index,motor);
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
                } else if(key=='p') {
                    try {d.saveCloud("cloud.ply");} catch(const std::exception& e){std::cerr<<e.what()<<'\n';}
                } else if(motor&&(key=='w'||key=='x')){
                    d.tilt=std::max(-30,std::min(30,d.tilt+(key=='w'?5:-5)));
                    if(freenect_set_tilt_degs(d.dev,d.tilt)<0) std::cerr<<"Tilt command failed\n";
                } else if(motor&&key>='1'&&key<='3'){
                    if(freenect_set_led(d.dev,static_cast<freenect_led_options>(key-'0'))<0) std::cerr<<"LED command failed\n";
                }
            }
            timeval timeout{};timeout.tv_usec=10000;
            KinectDevice::check(freenect_process_events_timeout(d.ctx,&timeout),"USB event processing failed");
            if(d.depthFrames!=previous){
                previous=d.depthFrames;lastFrame=std::chrono::steady_clock::now();
                recorder_.capture(d.depth,d.infrared?d.ir:d.rgb,d.depthTime,d.rgbTime,d.infrared);
            }
            if(std::chrono::steady_clock::now()-lastFrame>std::chrono::seconds(5)) throw std::runtime_error("No depth frames for five seconds");
            {std::lock_guard<std::mutex> lock(mutex_);
             latest_={d.depth,d.rgb,d.ir,d.depthFrames,d.videoFrames,d.depthTime,d.rgbTime,d.infrared};}
        }
    } catch(const std::exception& e){std::lock_guard<std::mutex> lock(mutex_);error_=e.what();}
    stopping_=true;
}
