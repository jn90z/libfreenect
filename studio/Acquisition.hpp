// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "Recorder.hpp"
#include "PointCloud.hpp"
#include "Geometry.hpp"
#include "FramePipeline.hpp"
#include <opencv2/opencv.hpp>
#include <atomic>
#include <chrono>
#include <deque>
#include <mutex>
#include <thread>
#include <string>
#include <cstdint>

struct FrameSnapshot {
    std::shared_ptr<const cv::Mat> depth, rgb, ir;
    uint64_t depthFrames=0, videoFrames=0;
    uint32_t depthTime=0, rgbTime=0;
    bool infrared=false;
    CloudCalibration calibration;
    uint64_t poolDrops=0,pairDrops=0;
    std::shared_ptr<const ColorRegistration> registration;
};

class Acquisition {
    Recorder& recorder_;
    std::atomic<bool> stopping_{false};
    std::thread worker_;
    mutable std::mutex mutex_;
    FrameSnapshot latest_;
    std::deque<char> commands_;
    std::string error_;
    void run(int index,bool motor,uint32_t maxSkew);
public:
    explicit Acquisition(Recorder& recorder):recorder_(recorder){}
    ~Acquisition(){stop();}
    void start(int index,bool motor,uint32_t maxSkew);
    void stop();
    bool command(char key);
    FrameSnapshot snapshot() const;
    std::string error() const;
    static int probe();
};
