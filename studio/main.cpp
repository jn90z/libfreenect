// SPDX-License-Identifier: Apache-2.0
#include "Recorder.hpp"
#include "Acquisition.hpp"
#include <opencv2/opencv.hpp>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

int main(int argc,char** argv) {
    try {
        int index=0; bool motor=true, probe=false; uint32_t maxSkew=1000000;
        for(int i=1;i<argc;++i) {
            std::string a=argv[i];
            if(a=="--help") { std::cout<<"kinect-studio [--device N] [--camera-only] [--probe] [--max-skew-ticks N]\nQ/ESC quit, P export PLY, S save frames, W/X tilt, 1/2/3 LED, I switch IR/RGB, R record\n"; return 0; }
            if(a=="--camera-only") motor=false;
            else if(a=="--probe") probe=true;
            else if(a=="--max-skew-ticks" && i+1<argc) {auto value=std::stoull(argv[++i]);if(value>2147483647ULL)throw std::runtime_error("Invalid max skew");maxSkew=static_cast<uint32_t>(value);}
            else if(a=="--device" && i+1<argc) index=std::stoi(argv[++i]);
            else throw std::runtime_error("Unknown or incomplete argument: "+a);
        }
        if(probe){int n=Acquisition::probe();std::cout<<"Kinect devices: "<<n<<'\n';return n>0?0:2;}
        Recorder recorder;
        Acquisition acquisition(recorder);
        CloudExporter exporter;
        acquisition.start(index,motor,maxSkew);
        cv::namedWindow("Kinect Studio",cv::WINDOW_NORMAL);
        uint64_t lastDepthCount=0,lastVideoCount=0;
        double depthFps=0,videoFps=0;
        auto fpsTime=std::chrono::steady_clock::now();
        cv::Mat color,view,gray,combined;
        uint64_t renderedDepth=0,renderedVideo=0,lastDrops=0;
        bool renderedIR=false,lastRecording=false,firstRender=true;
        for(;;) {
            if(!acquisition.error().empty()) throw std::runtime_error(acquisition.error());
            const auto s=acquisition.snapshot();
            auto now=std::chrono::steady_clock::now();
            double seconds=std::chrono::duration<double>(now-fpsTime).count();
            bool fpsChanged=seconds>=1.0;
            if(fpsChanged) { depthFps=s.depthFrames>=lastDepthCount?(s.depthFrames-lastDepthCount)/seconds:0; videoFps=s.videoFrames>=lastVideoCount?(s.videoFrames-lastVideoCount)/seconds:0; lastDepthCount=s.depthFrames; lastVideoCount=s.videoFrames; fpsTime=now; }
            bool recording=recorder.active(); auto drops=recorder.dropped();
            if(firstRender||fpsChanged||renderedDepth!=s.depthFrames||renderedVideo!=s.videoFrames||renderedIR!=s.infrared||recording!=lastRecording||drops!=lastDrops){
            firstRender=false; renderedDepth=s.depthFrames;renderedVideo=s.videoFrames;renderedIR=s.infrared;lastRecording=recording;lastDrops=drops;
            color.create(480,640,CV_8UC3);color.setTo(0);view.create(480,640,CV_8UC3);view.setTo(0);
            if(s.rgb && !s.rgb->empty()) s.rgb->copyTo(color);
            if(s.infrared&&s.ir && !s.ir->empty()) { cv::resize(*s.ir,gray,{640,480}); cv::cvtColor(gray,color,cv::COLOR_GRAY2BGR); }
            if(s.depth && !s.depth->empty()) {
                s.depth->convertTo(gray,CV_8U,255.0/4500.0);
                cv::applyColorMap(gray,view,cv::COLORMAP_TURBO);
                view.setTo(cv::Scalar(0,0,0),*s.depth==0);
            }
            cv::putText(color,std::string(s.infrared?"IR ":"RGB ")+std::to_string(int(videoFps))+" FPS", {12,28},cv::FONT_HERSHEY_SIMPLEX,.7,{255,255,255},2);
            cv::putText(view,"Depth (mm) "+std::to_string(int(depthFps))+" FPS", {12,28},cv::FONT_HERSHEY_SIMPLEX,.7,{255,255,255},2);
            cv::hconcat(color,view,combined);
            cv::putText(combined,"I: IR/RGB  R: record  P: PLY  S: snapshots  W/X: tilt  1/2/3: LED  Q: quit",{12,465},cv::FONT_HERSHEY_SIMPLEX,.55,{255,255,255},1);
            if(recorder.active()) cv::putText(combined,"REC drop:"+std::to_string(recorder.dropped())+" pair:"+std::to_string(s.pairDrops)+" pool:"+std::to_string(s.poolDrops),{750,28},cv::FONT_HERSHEY_SIMPLEX,.8,{0,0,255},2);
            cv::imshow("Kinect Studio",combined);
            }
            auto exportResult=exporter.poll();if(!exportResult.empty())std::cout<<exportResult<<'\n';
            int key=cv::waitKey(5)&255;
            if(key==27||key=='q'||cv::getWindowProperty("Kinect Studio",cv::WND_PROP_VISIBLE)<1) break;
            if(key=='i' && !acquisition.command('i')) std::cerr<<"Command queue full\n";
            if(!recorder.error().empty()) throw std::runtime_error(recorder.error());
            if(key=='r') { if(recorder.active()) recorder.stop(); else recorder.start(); }
            if(key=='p' && (!s.depth || !exporter.start("cloud.ply",s.depth->clone(),s.calibration))) std::cerr<<"Export busy or no depth frame\n";
            if(key=='s') {
                if(s.infrared&&s.ir && !s.ir->empty()&&!cv::imwrite("ir.png",*s.ir)) std::cerr<<"IR save failed\n";
                if(s.rgb && !s.rgb->empty()&&!cv::imwrite("rgb.png",*s.rgb)) std::cerr<<"RGB save failed\n";
                if(s.depth && !s.depth->empty()&&!cv::imwrite("depth-mm.png",*s.depth)) std::cerr<<"Depth save failed\n";
            }
            if(motor&&(key=='w'||key=='x'||(key>='1'&&key<='3')) && !acquisition.command(static_cast<char>(key))) std::cerr<<"Command queue full\n";
        }
        acquisition.stop();
        recorder.stop();
        if(!acquisition.error().empty()) throw std::runtime_error(acquisition.error());
        if(!recorder.error().empty()) throw std::runtime_error(recorder.error());
        return 0;
    } catch(const std::exception& e) { std::cerr<<"Kinect Studio: "<<e.what()<<'\n'; return 1; }
}
