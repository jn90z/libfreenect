// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <opencv2/core.hpp>
#include <memory>
#include <vector>
#include <deque>
#include <cstdint>
#include <limits>
#include <stdexcept>

// The producer owns each slot. Consumers retain a shared lease, never a mutable view.
// Only the acquisition thread calls acquire().
class FramePool {
    std::vector<std::shared_ptr<cv::Mat>> slots_;
public:
    explicit FramePool(size_t capacity=16):slots_(capacity){
        if(!capacity)throw std::invalid_argument("Empty frame pool");
        for(auto& s:slots_)s=std::make_shared<cv::Mat>();
    }
    std::shared_ptr<cv::Mat> acquire(int rows,int cols,int type){
        for(auto& s:slots_)if(s.use_count()==1){s->create(rows,cols,type);return s;}
        return {};
    }
};
struct TimedFrame {
    std::shared_ptr<const cv::Mat> image;
    uint32_t timestamp=0;
};
inline uint32_t timestampDistance(uint32_t a,uint32_t b){
    uint32_t forward=a-b,backward=b-a;
    return forward<backward?forward:backward;
}
// Bounded, one-to-one nearest match among frames already received.
// Device timestamps are kept in native ticks rather than assuming milliseconds.
class FramePairer {
    std::deque<TimedFrame> depth_,video_;
    static constexpr size_t capacity_=4;
    uint64_t discarded_=0;
public:
    void clear(){depth_.clear();video_.clear();}
    uint64_t discarded()const{return discarded_;}
    template<class Consumer>
    void push(bool isDepth,TimedFrame frame,uint32_t maxSkew,Consumer consume){
        auto& own=isDepth?depth_:video_;auto& other=isDepth?video_:depth_;
        auto best=other.end();uint32_t distance=std::numeric_limits<uint32_t>::max();
        for(auto it=other.begin();it!=other.end();++it){
            auto d=timestampDistance(frame.timestamp,it->timestamp);
            if(d<distance){distance=d;best=it;}
        }
        if(best!=other.end()&&distance<=maxSkew){
            if(isDepth)consume(frame,*best);else consume(*best,frame);
            other.erase(best);
        }else{
            if(own.size()==capacity_){own.pop_front();++discarded_;}
            own.push_back(std::move(frame));
        }
    }
};
