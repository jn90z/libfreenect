// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "Geometry.hpp"
#include <filesystem>
#include <memory>
#include <vector>
struct SessionFrame {cv::Mat depth,video;uint32_t depthTime=0,videoTime=0;bool infrared=false;};
struct SessionMetadata {CloudCalibration calibration;std::shared_ptr<const ColorRegistration> registration;bool synthetic=false;};
void writeSessionMetadata(const std::filesystem::path& dir,const SessionMetadata& m);
class Session {
    struct Entry {uint32_t d,v;bool ir;std::string depth,video;};
    std::filesystem::path dir_;
    std::vector<Entry> entries_;
    SessionMetadata metadata_;
public:
    void open(const std::filesystem::path& dir);
    size_t size()const{return entries_.size();}
    const SessionMetadata& metadata()const{return metadata_;}
    SessionFrame load(size_t index)const;
};
