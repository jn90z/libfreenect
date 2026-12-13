#include "FramePipeline.hpp"
#include <iostream>
int main(){
    try{
        FramePool pool(2);
        auto a=pool.acquire(2,2,CV_16UC1),b=pool.acquire(2,2,CV_16UC1);
        if(!a||!b||pool.acquire(2,2,CV_16UC1))return 1;
        a->setTo(123);auto ptr=a->data;std::shared_ptr<const cv::Mat> lease=a;a.reset();
        if(pool.acquire(2,2,CV_16UC1)||lease->at<uint16_t>(0,0)!=123)return 2;
        lease.reset();auto reused=pool.acquire(2,2,CV_16UC1);if(!reused||reused->data!=ptr)return 3;
        FramePairer p;int pairs=0;
        auto consume=[&](const TimedFrame& d,const TimedFrame& v){if(timestampDistance(d.timestamp,v.timestamp)>10)throw std::runtime_error("skew");++pairs;};
        p.push(true,{reused,0xfffffffeu},10,consume);p.push(false,{b,2},10,consume);
        if(pairs!=1)return 4;
        p.push(false,{b,3},10,consume);if(pairs!=1)return 5;
        p.clear();for(uint32_t i=0;i<5;++i)p.push(true,{reused,100+i},10,consume);
        if(p.discarded()!=1)return 6;
        p.clear();p.push(false,{b,100},10,consume);if(pairs!=1)return 7;
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 8;}
}
