#include "Recorder.hpp"
#include <opencv2/imgcodecs.hpp>
#include <chrono>
#include <iostream>
int main(){
    auto dir=std::filesystem::temp_directory_path()/("kinect-recorder-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    int result=0;
    try {
        Recorder r; r.start(dir);
        auto session=r.session();
        if(!session)throw std::runtime_error("missing session token");
        cv::Mat depth(8,8,CV_16UC1,cv::Scalar(1234)),video(8,8,CV_8UC3,cv::Scalar(10,20,30));
        if(!r.capture(depth,video,1,2,false)) throw std::runtime_error("capture rejected");
        depth.setTo(0); video.setTo(0); r.stop();
        if(r.session()!=0)throw std::runtime_error("session still active");
        auto saved=cv::imread((dir/"00000000-depth.png").string(),cv::IMREAD_UNCHANGED);
        if(r.written()!=1||!r.error().empty()||saved.type()!=CV_16UC1||saved.empty()||saved.at<uint16_t>(0,0)!=1234) throw std::runtime_error("recording roundtrip failed");
        if(r.capture(depth,video,3,4,false)) throw std::runtime_error("accepted after stop");
        r.start(dir/"second");
        if(r.session()==session||r.capture(depth,video,3,4,false,session))throw std::runtime_error("stale session accepted");
        r.stop();
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';result=1;}
    std::filesystem::remove_all(dir);return result;
}
