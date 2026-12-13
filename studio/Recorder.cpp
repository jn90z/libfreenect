// SPDX-License-Identifier: Apache-2.0
#include "Recorder.hpp"
#include <opencv2/imgcodecs.hpp>
#include <chrono>
#include <iomanip>
#include <sstream>
#include <stdexcept>

Recorder::~Recorder(){ stop(); }
bool Recorder::active() const { std::lock_guard<std::mutex> lock(mutex_); return accepting_; }
uint64_t Recorder::session() const { std::lock_guard<std::mutex> lock(mutex_); return accepting_?generation_:0; }
uint64_t Recorder::dropped() const { std::lock_guard<std::mutex> lock(mutex_); return dropped_; }
uint64_t Recorder::written() const { std::lock_guard<std::mutex> lock(mutex_); return written_; }
std::string Recorder::error() const { std::lock_guard<std::mutex> lock(mutex_); return error_; }
void Recorder::start(){
    auto stamp=std::chrono::system_clock::now().time_since_epoch();
    start("session-"+std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(stamp).count()));
}
void Recorder::start(const std::filesystem::path& dir){
    stop();
    if(!std::filesystem::create_directory(dir)) throw std::runtime_error("Recording directory already exists");
    dir_=dir; manifest_.clear(); manifest_.open(dir_/"frames.csv");
    if(!manifest_) throw std::runtime_error("Cannot create recording manifest");
    manifest_<<"sequence,depth_timestamp,video_timestamp,mode,depth_file,video_file\n";
    { std::lock_guard<std::mutex> lock(mutex_); ++generation_; accepting_=true; stopping_=false; dropped_=written_=0; error_.clear(); }
    try { worker_=std::thread(&Recorder::run,this); }
    catch(...) { std::lock_guard<std::mutex> lock(mutex_); accepting_=false; stopping_=true; manifest_.close(); throw; }
}
void Recorder::stop(){
    { std::lock_guard<std::mutex> lock(mutex_); accepting_=false; stopping_=true; }
    ready_.notify_all();
    if(worker_.joinable()) worker_.join();
    if(manifest_.is_open()) manifest_.close();
}
bool Recorder::capture(const cv::Mat& depth,const cv::Mat& video,uint32_t dt,uint32_t vt,bool ir,uint64_t expectedSession){
    if(depth.empty()||video.empty()) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    if(!accepting_||(expectedSession&&expectedSession!=generation_)) return false;
    if(queue_.size()>=capacity_){ ++dropped_; return false; }
    queue_.push_back({depth.clone(),video.clone(),dt,vt,ir});
    ready_.notify_one(); return true;
}
void Recorder::run(){
    uint64_t sequence=0;
    try {
        for(;;){
            Frame f;
            { std::unique_lock<std::mutex> lock(mutex_);
              ready_.wait(lock,[&]{return stopping_||!queue_.empty();});
              if(queue_.empty()&&stopping_) break;
              f=std::move(queue_.front()); queue_.pop_front(); }
            std::ostringstream name; name<<std::setw(8)<<std::setfill('0')<<sequence;
            std::string d=name.str()+"-depth.png",v=name.str()+"-video.png";
            const std::vector<int> options={cv::IMWRITE_PNG_COMPRESSION,1};
            if(!cv::imwrite((dir_/d).string(),f.depth,options)||!cv::imwrite((dir_/v).string(),f.video,options)) throw std::runtime_error("Recording image write failed");
            manifest_<<sequence++<<','<<f.dt<<','<<f.vt<<','<<(f.ir?"IR":"RGB")<<','<<d<<','<<v<<'\n';
            manifest_.flush(); if(!manifest_) throw std::runtime_error("Recording manifest write failed");
            {std::lock_guard<std::mutex> lock(mutex_); ++written_;}
        }
    } catch(const std::exception& e){
        std::lock_guard<std::mutex> lock(mutex_); error_=e.what(); accepting_=false; stopping_=true; dropped_+=queue_.size()+1; queue_.clear();
    }
}
