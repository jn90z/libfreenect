// SPDX-License-Identifier: Apache-2.0
#include <libfreenect.h>
#include <libfreenect_registration.h>
#include <opencv2/opencv.hpp>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

struct Studio {
    freenect_context* ctx = nullptr;
    freenect_device* dev = nullptr;
    bool depthRunning = false, videoRunning = false;
    bool registered = false;
    cv::Mat depth, rgb;
    uint32_t depthTime = 0, rgbTime = 0;
    int tilt = 0;
    ~Studio() {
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
        auto* s = static_cast<Studio*>(freenect_get_user(d));
        s->depth = cv::Mat(480, 640, CV_16UC1, data).clone();
        s->depthTime = ts;
    }
    static void videoCallback(freenect_device* d, void* data, uint32_t ts) {
        auto* s = static_cast<Studio*>(freenect_get_user(d));
        cv::cvtColor(cv::Mat(480, 640, CV_8UC3, data), s->rgb, cv::COLOR_RGB2BGR);
        s->rgbTime = ts;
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
int main(int argc,char** argv) {
    try {
        int index=0; bool motor=true, probe=false;
        for(int i=1;i<argc;++i) {
            std::string a=argv[i];
            if(a=="--help") { std::cout<<"kinect-studio [--device N] [--camera-only] [--probe]\nQ/ESC quit, P export PLY, S save frames, W/X tilt, 1/2/3 LED\n"; return 0; }
            if(a=="--camera-only") motor=false;
            else if(a=="--probe") probe=true;
            else if(a=="--device" && i+1<argc) index=std::stoi(argv[++i]);
            else throw std::runtime_error("Unknown or incomplete argument: "+a);
        }
        Studio s;
        if(probe) {
            Studio::check(freenect_init(&s.ctx,nullptr),"USB initialization failed");
            int n=freenect_num_devices(s.ctx);
            std::cout<<"Kinect devices: "<<n<<'\n'; return n>0?0:2;
        }
        s.open(index,motor);
        cv::namedWindow("Kinect Studio",cv::WINDOW_NORMAL);
        auto lastFrame=std::chrono::steady_clock::now();
        uint32_t previous=0; bool received=false;
        for(;;) {
            timeval timeout{}; timeout.tv_usec=10000;
            Studio::check(freenect_process_events_timeout(s.ctx,&timeout),"USB event processing failed");
            if(!s.depth.empty() && (!received || s.depthTime!=previous)) {
                previous=s.depthTime; received=true; lastFrame=std::chrono::steady_clock::now();
            }
            if(std::chrono::steady_clock::now()-lastFrame>std::chrono::seconds(5)) throw std::runtime_error("No depth frames for five seconds");
            cv::Mat color=cv::Mat::zeros(480,640,CV_8UC3), view=color.clone();
            if(!s.rgb.empty()) color=s.rgb.clone();
            if(!s.depth.empty()) {
                cv::Mat gray;
                s.depth.convertTo(gray,CV_8U,255.0/4500.0);
                cv::applyColorMap(gray,view,cv::COLORMAP_TURBO);
                view.setTo(cv::Scalar(0,0,0),s.depth==0);
            }
            cv::putText(color,"RGB", {12,28},cv::FONT_HERSHEY_SIMPLEX,.7,{255,255,255},2);
            cv::putText(view,"Depth (mm)", {12,28},cv::FONT_HERSHEY_SIMPLEX,.7,{255,255,255},2);
            cv::Mat combined; cv::hconcat(color,view,combined);
            cv::putText(combined,"P: PLY  S: snapshots  W/X: tilt  1/2/3: LED  Q: quit",{12,465},cv::FONT_HERSHEY_SIMPLEX,.55,{255,255,255},1);
            cv::imshow("Kinect Studio",combined);
            int key=cv::waitKey(1)&255;
            if(key==27||key=='q'||cv::getWindowProperty("Kinect Studio",cv::WND_PROP_VISIBLE)<1) break;
            if(key=='p') s.saveCloud("cloud.ply");
            if(key=='s') {
                if(!s.rgb.empty()&&!cv::imwrite("rgb.png",s.rgb)) std::cerr<<"RGB save failed\n";
                if(!s.depth.empty()&&!cv::imwrite("depth-mm.png",s.depth)) std::cerr<<"Depth save failed\n";
            }
            if(motor&&(key=='w'||key=='x')) {
                s.tilt=std::max(-30,std::min(30,s.tilt+(key=='w'?5:-5)));
                if(freenect_set_tilt_degs(s.dev,s.tilt)<0) std::cerr<<"Tilt command failed\n";
            }
            if(motor && key>='1'&&key<='3') {
                if(freenect_set_led(s.dev,static_cast<freenect_led_options>(key-'0'))<0) std::cerr<<"LED command failed\n";
            }
        }
        return 0;
    } catch(const std::exception& e) { std::cerr<<"Kinect Studio: "<<e.what()<<'\n'; return 1; }
}
