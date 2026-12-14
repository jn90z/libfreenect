#include "Session.hpp"
#include "Recorder.hpp"
#include <chrono>
#include <iostream>
int main(){
    auto dir=std::filesystem::temp_directory_path()/("session-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    int code=0;
    try{
        Recorder r;r.start(dir);writeSessionMetadata(dir,{{-.5,-.4,.002,.002},{},true});
        cv::Mat d(480,640,CV_16UC1,cv::Scalar(1234)),v(480,640,CV_8UC3,cv::Scalar(1,2,3));
        if(!r.capture(d,v,10,12,false))throw std::runtime_error("capture");
        r.stop();Session s;s.open(dir);auto f=s.load(0);
        if(s.size()!=1||!s.metadata().synthetic||s.metadata().calibration.dx!=.002||f.depthTime!=10||f.depth.at<uint16_t>(0,0)!=1234)throw std::runtime_error("roundtrip");
        std::filesystem::remove(dir/"calibration.txt");s.open(dir);if(s.metadata().calibration.dx!=0)throw std::runtime_error("legacy");
        std::ofstream manifest(dir/"frames.csv",std::ios::app);manifest<<"1,10,12,RGB,../escape.png,foo.png\n";manifest.close();
        bool rejected=false;try{s.open(dir);}catch(...){rejected=true;}if(!rejected)throw std::runtime_error("path validation");
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';code=1;}
    std::filesystem::remove_all(dir);return code;
}
