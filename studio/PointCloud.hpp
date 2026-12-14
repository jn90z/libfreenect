// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <opencv2/core.hpp>
#include <filesystem>
#include <future>
#include <string>
struct CloudCalibration { double x0=0,y0=0,dx=0,dy=0; };
size_t writeBinaryPly(const std::filesystem::path& path,const cv::Mat& depth,CloudCalibration cal,const cv::Mat& color={});
class CloudExporter {
    std::future<size_t> job_;
public:
    bool busy() const;
    std::string poll();
    bool start(const std::filesystem::path& path,const cv::Mat& depth,CloudCalibration cal,const cv::Mat& color={});
};
