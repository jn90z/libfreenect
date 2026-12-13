// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <opencv2/core.hpp>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>
#include <cstdint>
#include <string>

class Recorder {
    struct Frame { cv::Mat depth, video; uint32_t dt, vt; bool ir; };
    mutable std::mutex mutex_;
    std::condition_variable ready_;
    std::deque<Frame> queue_;
    std::thread worker_;
    std::filesystem::path dir_;
    std::ofstream manifest_;
    bool accepting_=false, stopping_=false;
    uint64_t dropped_=0, written_=0, generation_=0;
    std::string error_;
    static constexpr size_t capacity_=8;
    void run();
public:
    ~Recorder();
    bool active() const;
    uint64_t session() const;
    uint64_t dropped() const;
    uint64_t written() const;
    std::string error() const;
    void start(const std::filesystem::path& dir);
    void start();
    void stop();
    bool capture(const cv::Mat& depth,const cv::Mat& video,uint32_t dt,uint32_t vt,bool ir,uint64_t expectedSession=0);
};
