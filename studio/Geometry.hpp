// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "PointCloud.hpp"
#include <optional>
#include <cmath>
#include <vector>
#include <cstdint>
struct ColorRegistration {
    int width=640,height=480,offset=0;
    std::vector<cv::Vec2i> coordinates;
    std::vector<int32_t> shifts;
};
inline std::optional<cv::Vec3d> worldPoint(const cv::Mat& depth,CloudCalibration c,int x,int y){
    if(depth.type()!=CV_16UC1||x<0||y<0||x>=depth.cols||y>=depth.rows||
       !std::isfinite(c.x0)||!std::isfinite(c.y0)||!std::isfinite(c.dx)||!std::isfinite(c.dy)||c.dx<=0||c.dy<=0)return {};
    int mm=depth.at<uint16_t>(y,x);if(mm<=0||mm>=10000)return {};
    double z=mm*.001;return cv::Vec3d((c.x0+x*c.dx)*z,(c.y0+y*c.dy)*z,z);
}
cv::Mat registerColor(const cv::Mat& depth,const cv::Mat& bgr,const ColorRegistration& reg);
