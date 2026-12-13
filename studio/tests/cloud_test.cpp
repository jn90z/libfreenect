#include "PointCloud.hpp"
#include <fstream>
#include <chrono>
#include <iostream>
#include <iterator>
#include <cstring>
#include <cmath>
#include <cstdint>
int main(){
    auto path=std::filesystem::temp_directory_path()/("cloud-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".ply");
    int result=0;
    try{
        cv::Mat d(1,3,CV_16UC1);d.at<uint16_t>(0,0)=1000;d.at<uint16_t>(0,1)=0;d.at<uint16_t>(0,2)=2000;
        if(writeBinaryPly(path,d,{0,0,.01,.01})!=2)throw std::runtime_error("vertex count");
        std::ifstream in(path,std::ios::binary);std::string data((std::istreambuf_iterator<char>(in)),{});
        auto offset=data.find("end_header\n");if(offset==std::string::npos||data.find("format binary_little_endian 1.0")==std::string::npos)throw std::runtime_error("header");
        offset+=11;if(data.size()-offset!=24)throw std::runtime_error("payload size");
        auto read=[&](size_t pos){uint32_t bits=0;for(int i=0;i<4;++i)bits|=uint32_t(static_cast<unsigned char>(data[offset+pos+i]))<<(8*i);float f;std::memcpy(&f,&bits,4);return f;};
        if(std::abs(read(8)-1)>1e-6||std::abs(read(12)-.04)>1e-6||std::abs(read(20)-2)>1e-6)throw std::runtime_error("coordinates");
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';result=1;}
    std::filesystem::remove(path);return result;
}
