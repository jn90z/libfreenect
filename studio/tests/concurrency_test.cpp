// SPDX-License-Identifier: Apache-2.0
#include "Recorder.hpp"
#include "FramePipeline.hpp"
#include <atomic>
#include <chrono>
#include <thread>
#include <iostream>
#include <mutex>
#include <stdexcept>

int main(){
    const auto dir=std::filesystem::temp_directory_path()/("studio-stress-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    int result=0;
    try{
        std::filesystem::create_directory(dir);
        Recorder recorder;
        std::atomic<bool> stop{false},failed{false};
        std::atomic<uint64_t> accepted{0};
        FramePool pool(4);
        std::mutex mutex;
        std::shared_ptr<const cv::Mat> latest;
        std::thread consumer([&]{
            while(!stop){
                std::shared_ptr<const cv::Mat> frame;
                {std::lock_guard<std::mutex> lock(mutex);frame=latest;}
                if(frame){
                    auto v=frame->at<uint16_t>(0,0);
                    std::this_thread::yield();
                    if(cv::countNonZero(*frame!=v)!=0)failed=true;
                }
                std::this_thread::sleep_for(std::chrono::microseconds(100));
            }
        });
        std::thread producer([&]{
            try{
                cv::Mat video(32,32,CV_8UC3,cv::Scalar(1,2,3));
                uint32_t i=0;
                while(!stop){
                    auto slot=pool.acquire(32,32,CV_16UC1);
                    if(slot){
                        slot->setTo(static_cast<uint16_t>(++i));
                        {std::lock_guard<std::mutex> lock(mutex);latest=slot;}
                        auto session=recorder.session();
                        if(session&&recorder.capture(*slot,video,i,i,false,session))++accepted;
                    }
                    std::this_thread::sleep_for(std::chrono::microseconds(100));
                }
            }catch(...){failed=true;}
        });
        try{
            uint64_t written=0;
            for(int i=0;i<12;++i){
                recorder.start(dir/std::to_string(i));
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
                recorder.stop();
                if(!recorder.error().empty())throw std::runtime_error(recorder.error());
                written+=recorder.written();
            }
            stop=true;producer.join();consumer.join();
            if(failed||written==0||written!=accepted)throw std::runtime_error("Concurrency invariant failed");
        }catch(...){stop=true;if(producer.joinable())producer.join();if(consumer.joinable())consumer.join();throw;}
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';result=1;}
    std::error_code ec;std::filesystem::remove_all(dir,ec);return result;
}
