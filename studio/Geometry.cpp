// SPDX-License-Identifier: Apache-2.0
#include "Geometry.hpp"
cv::Mat registerColor(const cv::Mat& depth,const cv::Mat& bgr,const ColorRegistration& r){
    if(depth.empty()||depth.type()!=CV_16UC1||bgr.type()!=CV_8UC3||depth.size()!=bgr.size()||
       depth.cols!=r.width||depth.rows!=r.height||r.coordinates.size()!=depth.total()||r.shifts.empty())return {};
    cv::Mat result=cv::Mat::zeros(depth.size(),CV_8UC3);
    std::vector<int> mapping(depth.total(),-1);
    std::vector<uint16_t> nearest(depth.total(),65535);
    for(int y=0;y<depth.rows;++y)for(int x=0;x<depth.cols;++x){
        size_t i=size_t(y)*depth.cols+x;int z=depth.at<uint16_t>(y,x);
        if(z<=0||z>=10000||size_t(z)>=r.shifts.size())continue;
        int64_t fixed=int64_t(r.coordinates[i][0])+r.shifts[z];
        if(fixed<0)continue;
        int64_t cx=fixed/256,cy=int64_t(r.coordinates[i][1])-r.offset;
        if(cx>=r.width||cy<0||cy>=r.height)continue;
        int j=int(cy*r.width+cx);mapping[i]=j;
        if(z<nearest[j])nearest[j]=uint16_t(z);
    }
    for(int y=0;y<depth.rows;++y)for(int x=0;x<depth.cols;++x){
        int j=mapping[size_t(y)*depth.cols+x];
        if(j>=0&&depth.at<uint16_t>(y,x)==nearest[j])result.at<cv::Vec3b>(y,x)=bgr.at<cv::Vec3b>(j/r.width,j%r.width);
    }
    return result;
}
