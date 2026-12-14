// SPDX-License-Identifier: Apache-2.0
#include "Session.hpp"
#include <opencv2/imgcodecs.hpp>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <stdexcept>
#include <limits>
#include <locale>
namespace {
uint32_t number(const std::string& s){
    size_t n=0;auto v=std::stoull(s,&n);
    if(n!=s.size()||v>UINT32_MAX)throw std::runtime_error("Invalid manifest number");return uint32_t(v);
}
bool filename(const std::string& s){
    return !s.empty()&&s.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-_.")==std::string::npos&&s!="."&&s!=".."&&std::filesystem::path(s).extension()==".png";
}
cv::Mat decode(const std::filesystem::path& path){
    std::ifstream in(path,std::ios::binary|std::ios::ate);
    auto size=in.tellg();if(!in||size<=0||size>32*1024*1024)throw std::runtime_error("Missing or oversized frame file");
    std::vector<unsigned char> bytes(static_cast<size_t>(size));in.seekg(0);in.read(reinterpret_cast<char*>(bytes.data()),size);if(!in)throw std::runtime_error("Frame read failed");
    return cv::imdecode(bytes,cv::IMREAD_UNCHANGED);
}
}
void writeSessionMetadata(const std::filesystem::path& dir,const SessionMetadata& m){
    std::ofstream out(dir/"calibration.txt");out.imbue(std::locale::classic());out<<std::setprecision(17)<<"KINECT_STUDIO_CALIBRATION 1\n"<<m.calibration.x0<<' '<<m.calibration.y0<<' '<<m.calibration.dx<<' '<<m.calibration.dy<<' '<<m.synthetic<<'\n';
    if(m.registration){
        const auto& r=*m.registration;
        out<<r.width<<' '<<r.height<<' '<<r.offset<<' '<<r.coordinates.size()<<' '<<r.shifts.size()<<'\n';
        for(auto p:r.coordinates)out<<p[0]<<' '<<p[1]<<'\n';
        for(auto s:r.shifts)out<<s<<'\n';
    }else out<<"0 0 0 0 0\n";
    out.close();if(!out)throw std::runtime_error("Calibration write failed");
}
void Session::open(const std::filesystem::path& dir){
    std::ifstream in(dir/"frames.csv");std::string line;
    if(!std::getline(in,line))throw std::runtime_error("Missing session manifest");
    if(!line.empty()&&line.back()=='\r')line.pop_back();
    if(line!="sequence,depth_timestamp,video_timestamp,mode,depth_file,video_file")throw std::runtime_error("Unsupported session format");
    std::vector<Entry> entries;
    while(std::getline(in,line)){
        if(!line.empty()&&line.back()=='\r')line.pop_back();
        std::istringstream row(line);std::vector<std::string> fields;std::string f;
        while(std::getline(row,f,','))fields.push_back(f);
        if(fields.size()!=6||number(fields[0])!=entries.size()||(fields[3]!="IR"&&fields[3]!="RGB")||!filename(fields[4])||!filename(fields[5]))throw std::runtime_error("Invalid session manifest row");
        entries.push_back({number(fields[1]),number(fields[2]),fields[3]=="IR",fields[4],fields[5]});
        if(entries.size()>1000000)throw std::runtime_error("Session frame limit exceeded");
    }
    if(entries.empty())throw std::runtime_error("No recorded frames");
    SessionMetadata meta;
    if(std::filesystem::exists(dir/"calibration.txt")){
        std::ifstream c(dir/"calibration.txt");c.imbue(std::locale::classic());std::string magic;int version;
        auto& p=meta.calibration;
        if(!(c>>magic>>version>>p.x0>>p.y0>>p.dx>>p.dy>>meta.synthetic)||magic!="KINECT_STUDIO_CALIBRATION"||version!=1||!std::isfinite(p.x0)||!std::isfinite(p.y0)||!std::isfinite(p.dx)||!std::isfinite(p.dy)||p.dx<=0||p.dy<=0)throw std::runtime_error("Invalid calibration metadata");
        auto r=std::make_shared<ColorRegistration>();size_t n,k;
        if(!(c>>r->width>>r->height>>r->offset>>n>>k))throw std::runtime_error("Invalid registration metadata");
        if(n||k){
            if(r->width!=640||r->height!=480||n!=307200||k<1||k>10000)throw std::runtime_error("Invalid registration dimensions");
            r->coordinates.resize(n);r->shifts.resize(k);
            for(auto& v:r->coordinates)if(!(c>>v[0]>>v[1]))throw std::runtime_error("Truncated registration");
            for(auto& v:r->shifts)if(!(c>>v))throw std::runtime_error("Truncated shifts");
            meta.registration=r;
        }
    }
    dir_=dir;entries_=std::move(entries);metadata_=std::move(meta);
}
SessionFrame Session::load(size_t index)const{
    const auto& e=entries_.at(index);
    auto d=decode(dir_/e.depth),v=decode(dir_/e.video);
    if(d.type()!=CV_16UC1||d.empty()||d.cols!=640||d.rows!=480||v.empty()||v.cols!=640||v.rows!=(e.ir?488:480)||v.type()!=(e.ir?CV_8UC1:CV_8UC3))throw std::runtime_error("Invalid recording frame dimensions or type");
    return {d,v,e.d,e.v,e.ir};
}
