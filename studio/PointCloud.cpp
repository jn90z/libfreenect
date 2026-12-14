// SPDX-License-Identifier: Apache-2.0
#include "PointCloud.hpp"
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <vector>
#include <chrono>
#include <cstdint>

namespace {
void appendFloat(std::vector<unsigned char>& bytes,float value){
    static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559,"PLY requires IEEE 754 float32");
    uint32_t bits;std::memcpy(&bits,&value,4);
    for(int i=0;i<4;++i) bytes.push_back(static_cast<unsigned char>(bits>>(8*i)));
}
}
size_t writeBinaryPly(const std::filesystem::path& path,const cv::Mat& depth,CloudCalibration cal,const cv::Mat& color){
    if(depth.empty()||depth.type()!=CV_16UC1) throw std::runtime_error("No valid depth image");
    if(!std::isfinite(cal.x0)||!std::isfinite(cal.y0)||!std::isfinite(cal.dx)||!std::isfinite(cal.dy)||cal.dx<=0||cal.dy<=0) throw std::runtime_error("Invalid camera calibration");
    const bool colored=!color.empty();
    if(colored&&(color.type()!=CV_8UC3||color.size()!=depth.size()))throw std::runtime_error("Invalid registered color image");
    const size_t vertexSize=colored?15:12;
    std::vector<unsigned char> bytes;bytes.reserve(depth.total()*vertexSize);
    for(int y=0;y<depth.rows;++y){
        const auto* row=depth.ptr<uint16_t>(y);
        for(int x=0;x<depth.cols;++x){
            int z=row[x];if(z<=0||z>=10000)continue;
            double meters=z/1000.0;
            appendFloat(bytes,static_cast<float>((cal.x0+x*cal.dx)*meters));
            appendFloat(bytes,static_cast<float>((cal.y0+y*cal.dy)*meters));
            appendFloat(bytes,static_cast<float>(meters));
            if(colored){auto bgr=color.at<cv::Vec3b>(y,x);bytes.push_back(bgr[2]);bytes.push_back(bgr[1]);bytes.push_back(bgr[0]);}
        }
    }
    std::ofstream out(path,std::ios::binary);
    if(!out)throw std::runtime_error("Cannot create PLY");
    size_t count=bytes.size()/vertexSize;
    out<<"ply\nformat binary_little_endian 1.0\ncomment coordinates in meters\n"
       <<"element vertex "<<count<<"\nproperty float x\nproperty float y\nproperty float z\n";
    if(colored)out<<"property uchar red\nproperty uchar green\nproperty uchar blue\n";
    out<<"end_header\n";
    if(!bytes.empty())out.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
    out.close();if(!out)throw std::runtime_error("PLY write failed");
    return count;
}
bool CloudExporter::busy() const {return job_.valid()&&job_.wait_for(std::chrono::seconds(0))!=std::future_status::ready;}
std::string CloudExporter::poll(){
    if(!job_.valid()||busy())return {};
    try{return "Saved "+std::to_string(job_.get())+" points to PLY";}
    catch(const std::exception& e){return std::string("PLY export failed: ")+e.what();}
}
bool CloudExporter::start(const std::filesystem::path& path,const cv::Mat& depth,CloudCalibration cal,const cv::Mat& color){
    if(job_.valid()||depth.empty())return false;
    job_=std::async(std::launch::async,[path,depth,cal,color]{return writeBinaryPly(path,depth,cal,color);});return true;
}
