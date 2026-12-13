// SPDX-License-Identifier: Apache-2.0
#include "FramePipeline.hpp"
#include "PointCloud.hpp"
#include <chrono>
#include <iostream>
#include <filesystem>
#include <iomanip>
using Clock=std::chrono::steady_clock;
template<class F> double measure(int n,F f){
    auto start=Clock::now();for(int i=0;i<n;++i)f(i);
    return std::chrono::duration<double,std::milli>(Clock::now()-start).count()/n;
}
int main(){
    try{
        constexpr int n=500;
        cv::Mat source(480,640,CV_16UC1,cv::Scalar(1500));
        FramePool pool(16);cv::Mat copy;std::shared_ptr<cv::Mat> slot;
        double clone=measure(n,[&](int){copy=source.clone();});
        double pooled=measure(n,[&](int){slot=pool.acquire(480,640,CV_16UC1);if(!slot)throw std::runtime_error("pool exhausted");source.copyTo(*slot);});
        FramePairer pairer;uint64_t pairs=0;auto consumer=[&](const TimedFrame&,const TimedFrame&){++pairs;};
        double pair=measure(n,[&](int i){auto t=uint32_t(i*100);pairer.push(true,{slot,t},10,consumer);pairer.push(false,{slot,t+2},10,consumer);});
        auto path=std::filesystem::temp_directory_path()/("studio-benchmark-"+std::to_string(Clock::now().time_since_epoch().count())+".ply");
        double cloud=measure(5,[&](int){writeBinaryPly(path,source,{-.5,-.4,.002,.002});});
        auto bytes=std::filesystem::file_size(path);std::filesystem::remove(path);
        std::cout<<std::fixed<<std::setprecision(6)<<"metric,ms_per_operation\nclone_depth,"<<clone<<"\npooled_copy_depth,"<<pooled<<"\nframe_pair,"<<pair<<"\nbinary_ply,"<<cloud<<"\n";
        std::cerr<<"pairs="<<pairs<<" ply_bytes="<<bytes<<"\n";return pairs==n?0:1;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
